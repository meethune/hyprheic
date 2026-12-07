#include "heic-schedule.hpp"
#include "heic-decoder.hpp"

#include <glib.h>
#include <libxml/parser.h>
#include <plist/plist.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string_view>
#include <type_traits>
#include <utility>

namespace {
    constexpr std::string_view APPLE_NS      = "http://ns.apple.com/namespace/1.0/";
    constexpr std::string_view BASE64        = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    constexpr std::size_t      MAX_XMP_BYTES = std::size_t{256} * 1024;
    constexpr std::uint32_t    MAX_ENTRIES   = 4096;

    bool                       appleH24(const xmlChar* name, const xmlNs* ns) {
        return name && ns && ns->href && std::string_view{reinterpret_cast<const char*>(name)} == "h24" && std::string_view{reinterpret_cast<const char*>(ns->href)} == APPLE_NS;
    }

    using TXmpValue = std::unique_ptr<xmlChar, decltype([](xmlChar* value) { xmlFree(value); })>;

    bool collectH24(xmlNode* node, TXmpValue& value) {
        for (; node; node = node->next) {
            if (node->type != XML_ELEMENT_NODE)
                continue;
            if (appleH24(node->name, node->ns)) {
                if (value)
                    return false;
                value.reset(xmlNodeGetContent(node));
            }
            for (auto* attr = node->properties; attr; attr = attr->next) {
                if (!appleH24(attr->name, attr->ns))
                    continue;
                if (value)
                    return false;
                value.reset(xmlNodeGetContent(reinterpret_cast<xmlNode*>(attr)));
            }
            if (!collectH24(node->children, value))
                return false;
        }
        return true;
    }

    std::uint64_t bigEndian(std::span<const std::uint8_t> bytes) {
        std::uint64_t value = 0;
        for (const auto byte : bytes)
            value = (value << 8U) | byte;
        return value;
    }

    using TPlistCheck = std::expected<void, std::string>;

    // Bound libplist's expanded object tree, not just the encoded packet. Only inspect
    // framing here; libplist still decodes scalar values and owns the resulting tree.
    struct SPlistBudget {
        std::span<const std::uint8_t> objects;
        std::span<const std::uint8_t> offsets;
        std::size_t                   offsetWidth;
        std::size_t                   refWidth;
        std::size_t                   remainingObjects = 32'768;
        std::size_t                   remainingBytes   = 2'097'152;

        TPlistCheck visit(std::uint64_t index, unsigned depth) {
            constexpr unsigned MAX_DEPTH = 32;
            if (depth >= MAX_DEPTH)
                return std::unexpected("binary plist exceeds nesting limit");
            if (remainingObjects == 0)
                return std::unexpected("binary plist exceeds expanded object limit");
            --remainingObjects;
            if (index >= offsets.size() / offsetWidth)
                return std::unexpected("invalid binary plist object reference");
            const auto offset = bigEndian(offsets.subspan(index * offsetWidth, offsetWidth));
            if (offset < 8 || offset >= objects.size())
                return std::unexpected("invalid binary plist object offset");

            auto       object = objects.subspan(offset);
            const auto marker = static_cast<unsigned>(object.front());
            const auto kind   = marker >> 4U;
            const auto info   = marker & 0xFU;
            object            = object.subspan(1);
            // libplist narrows 128-bit integers before callers can validate them.
            if (kind == 1U && info > 3U)
                return std::unexpected("unsupported binary plist integer width");
            if (kind <= 3U || kind == 8U) {
                if ((kind == 0U && (info == 0U || info == 8U || info == 9U)) ||
                    (kind == 1U && (1U << info) <= object.size()) ||
                    (kind == 2U && (info == 2U || info == 3U) && (1U << info) <= object.size()) ||
                    (kind == 3U && info == 3U && object.size() >= 8) || (kind == 8U && info + 1U <= object.size()))
                    return {};
                return std::unexpected("invalid binary plist scalar");
            }
            const bool container = kind == 0xAU || kind == 0xCU || kind == 0xDU;
            if (!container && kind != 4U && kind != 5U && kind != 6U)
                return std::unexpected("unsupported binary plist object type");

            std::uint64_t count = info;
            if (info == 0xFU) {
                if (object.empty() || object.front() < 0x10U || object.front() > 0x13U)
                    return std::unexpected("invalid binary plist object length");
                const auto width = 1U << (static_cast<unsigned>(object.front()) & 0xFU);
                if (width >= object.size())
                    return std::unexpected("truncated binary plist object length");
                count  = bigEndian(object.subspan(1, width));
                object = object.subspan(1 + width);
            }

            // A dictionary has one key reference and one value reference per entry.
            const auto unitBytes = container ? refWidth * (kind == 0xDU ? 2U : 1U) : (kind == 6U ? 2U : 1U);
            if (count > object.size() / unitBytes)
                return std::unexpected("truncated binary plist object");
            if (!container) {
                // UTF-16 conversion may allocate up to four bytes per code unit.
                const auto bytes = (count * (kind == 6U ? 4U : 1U)) + 1U;
                if (bytes > remainingBytes)
                    return std::unexpected("binary plist exceeds expanded byte limit");
                remainingBytes -= bytes;
                return {};
            }

            const auto referenceBytes = object.first(count * unitBytes);
            if (referenceBytes.size() / refWidth > remainingObjects)
                return std::unexpected("binary plist exceeds expanded object limit");
            // Revisit shared objects: libplist expands each reference independently.
            for (std::size_t pos = 0; pos < referenceBytes.size(); pos += refWidth) {
                if (auto child = visit(bigEndian(referenceBytes.subspan(pos, refWidth)), depth + 1U); !child)
                    return child;
            }
            return {};
        }
    };

    TPlistCheck checkBinaryPlist(std::span<const std::uint8_t> bytes) {
        constexpr std::size_t TRAILER_SIZE = 32;
        if (bytes.size() < 8 + TRAILER_SIZE)
            return std::unexpected("truncated binary property list");
        const auto trailer     = bytes.last<TRAILER_SIZE>();
        const auto offsetWidth = trailer[6];
        const auto refWidth    = trailer[7];
        const auto count       = bigEndian(trailer.subspan<8, 8>());
        const auto root        = bigEndian(trailer.subspan<16, 8>());
        const auto table       = bigEndian(trailer.subspan<24, 8>());
        const auto end         = bytes.size() - TRAILER_SIZE;
        if (offsetWidth == 0 || offsetWidth > 8 || refWidth == 0 || refWidth > 8 || table <= 8 || table > end || root >= count ||
            count > (end - table) / offsetWidth)
            return std::unexpected("invalid binary plist object table");
        SPlistBudget budget{bytes.first(table), bytes.subspan(table, count * offsetWidth), offsetWidth, refWidth};
        return budget.visit(root, 0);
    }

    std::expected<Hyprheic::TH24Schedule, std::string> parseSchedule(std::string_view text, std::span<const std::uint32_t> imageIds) {
        std::string encoded;
        for (char c : text) {
            if (!std::string_view{" \t\r\n"}.contains(c))
                encoded += c;
        }
        const auto end = encoded.find_last_not_of('=');
        if (end == std::string::npos || encoded.size() % 4 != 0 || encoded.size() - end - 1 > 2 ||
            std::string_view{encoded}.substr(0, end + 1).find_first_not_of(BASE64) != std::string_view::npos)
            return std::unexpected("invalid base64 data");

        gsize                                            size = 0;
        const std::unique_ptr<guchar, decltype(&g_free)> bytes{g_base64_decode(encoded.c_str(), &size), g_free};
        if (!bytes || size < 8 || !std::string_view{reinterpret_cast<const char*>(bytes.get()), size}.starts_with("bplist00"))
            return std::unexpected("expected a binary property list");
        if (auto checked = checkBinaryPlist(std::span{bytes.get(), size}); !checked)
            return std::unexpected(std::move(checked.error()));
        plist_t    raw    = nullptr;
        const auto status = plist_from_bin(reinterpret_cast<const char*>(bytes.get()), static_cast<std::uint32_t>(size), &raw);
        const std::unique_ptr<std::remove_pointer_t<plist_t>, decltype(&plist_free)> plist{raw, plist_free};
        if (status != PLIST_ERR_SUCCESS || plist_get_node_type(plist.get()) != PLIST_DICT)
            return std::unexpected("invalid binary property list");
        const auto table  = plist_dict_get_item(plist.get(), "ti");
        const auto length = plist_array_get_size(table);
        if (length == 0 || length > MAX_ENTRIES)
            return std::unexpected("invalid timetable size");

        constexpr auto         DAY = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::days{1});
        Hyprheic::TH24Schedule result;
        result.reserve(length);
        for (std::uint32_t i = 0; i < length; ++i) {
            const auto entry = plist_array_get_item(table, i);
            const auto index = plist_dict_get_item(entry, "i");
            const auto time  = plist_dict_get_item(entry, "t");
            if (plist_get_node_type(index) != PLIST_INT)
                return std::unexpected("invalid still index");
            std::uint64_t imageIndex = 0;
            plist_get_uint_val(index, &imageIndex);
            if (imageIndex >= imageIds.size())
                return std::unexpected("still index out of range");

            double fraction = 0;
            if (plist_get_node_type(time) == PLIST_REAL)
                plist_get_real_val(time, &fraction);
            else if (plist_get_node_type(time) == PLIST_INT) {
                std::uint64_t integerTime = 0;
                plist_get_uint_val(time, &integerTime);
                if (integerTime != 0)
                    return std::unexpected("invalid time of day");
            } else
                return std::unexpected("invalid time of day");
            if (!std::isfinite(fraction) || fraction < 0 || fraction >= 1)
                return std::unexpected("invalid time of day");

            const auto boundary = std::min(std::chrono::seconds{std::llround(fraction * static_cast<double>(DAY.count()))}, DAY - std::chrono::seconds{1});
            result.push_back({boundary, imageIds[imageIndex]});
        }
        std::ranges::sort(result, {}, &Hyprheic::SH24Entry::time);
        for (std::size_t i = 1; i < result.size(); ++i) {
            if (result[i - 1].time == result[i].time && result[i - 1].itemId != result[i].itemId)
                return std::unexpected("conflicting stills at the same time");
        }
        return result;
    }
}

Hyprheic::TH24Result Hyprheic::readH24Schedule(std::span<const SMetadataBlock> blocks, std::span<const std::uint32_t> imageIds) {
    std::optional<TH24Schedule> schedule;
    for (const auto& block : blocks) {
        if (block.type != "mime" || block.contentType != "application/rdf+xml" || block.payload.empty())
            continue;
        // Apple's XMP packet may include a trailing NUL outside its XML document.
        std::string_view packet{reinterpret_cast<const char*>(block.payload.data()), block.payload.size()};
        while (packet.ends_with('\0'))
            packet.remove_suffix(1);
        if (packet.empty())
            continue;
        const bool hasH24Hint = packet.contains(APPLE_NS) && packet.contains("h24");
        if (packet.size() > MAX_XMP_BYTES) {
            if (hasH24Hint)
                return std::unexpected("XMP packet exceeds schedule size limit");
            continue;
        }
        constexpr auto FLAGS = static_cast<unsigned>(XML_PARSE_NO_XXE) | static_cast<unsigned>(XML_PARSE_NONET) | static_cast<unsigned>(XML_PARSE_NOERROR) |
            static_cast<unsigned>(XML_PARSE_NOWARNING);
        const std::unique_ptr<xmlDoc, decltype(&xmlFreeDoc)> doc{xmlReadMemory(packet.data(), static_cast<int>(packet.size()), nullptr, nullptr, static_cast<int>(FLAGS)),
                                                                 xmlFreeDoc};
        if (!doc || doc->intSubset || doc->extSubset) {
            if (hasH24Hint)
                return std::unexpected("invalid schedule XMP");
            continue;
        }
        TXmpValue value;
        if (!collectH24(xmlDocGetRootElement(doc.get()), value) || (value && schedule))
            return std::unexpected("multiple h24 values");
        if (!value)
            continue;
        auto parsed = parseSchedule(reinterpret_cast<const char*>(value.get()), imageIds);
        if (!parsed)
            return std::unexpected(std::move(parsed.error()));
        schedule = std::move(*parsed);
    }
    return schedule;
}
