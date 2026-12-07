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

    bool                       appleField(const xmlChar* name, const xmlNs* ns, std::string_view field) {
        return name && ns && ns->href && std::string_view{reinterpret_cast<const char*>(name)} == field && std::string_view{reinterpret_cast<const char*>(ns->href)} == APPLE_NS;
    }

    using TXmpValue = std::unique_ptr<xmlChar, decltype([](xmlChar* value) { xmlFree(value); })>;

    bool collectAppleField(xmlNode* node, std::string_view field, TXmpValue& value) {
        for (; node; node = node->next) {
            if (node->type != XML_ELEMENT_NODE)
                continue;
            if (appleField(node->name, node->ns, field)) {
                if (value)
                    return false;
                value.reset(xmlNodeGetContent(node));
            }
            for (auto* attr = node->properties; attr; attr = attr->next) {
                if (!appleField(attr->name, attr->ns, field))
                    continue;
                if (value)
                    return false;
                value.reset(xmlNodeGetContent(reinterpret_cast<xmlNode*>(attr)));
            }
            if (!collectAppleField(node->children, field, value))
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

    std::expected<std::span<const std::uint8_t>, std::string> countedObject(std::span<const std::uint8_t> object, unsigned info, std::size_t unitBytes) {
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
        if (count > object.size() / unitBytes)
            return std::unexpected("truncated binary plist object");
        return object.first(count * unitBytes);
    }

    struct SPlistEntry {
        std::size_t   ordinal;
        std::uint64_t valueIndex;
    };

    // Bound libplist's expanded object tree, not just the encoded packet.
    struct SPlistBudget {
        std::span<const std::uint8_t> objects;
        std::span<const std::uint8_t> offsets;
        std::size_t                   offsetWidth;
        std::size_t                   refWidth;
        std::uint64_t                 root;
        std::size_t                   remainingObjects = 32'768;
        std::size_t                   remainingBytes   = 2'097'152;

        TPlistCheck                   visit(std::uint64_t index, unsigned depth) {
            constexpr unsigned MAX_DEPTH = 32;
            if (depth >= MAX_DEPTH)
                return std::unexpected("binary plist exceeds nesting limit");
            if (remainingObjects == 0)
                return std::unexpected("binary plist exceeds expanded object limit");
            --remainingObjects;

            auto framed = objectAt(index);
            if (!framed)
                return std::unexpected(std::move(framed.error()));
            const auto marker = static_cast<unsigned>(framed->front());
            const auto kind   = marker >> 4U;
            const auto info   = marker & 0xFU;
            const auto object = framed->subspan(1);
            // libplist narrows 128-bit integers before callers can validate them.
            if (kind == 1U && info > 3U)
                return std::unexpected("unsupported binary plist integer width");
            if (kind <= 3U || kind == 8U) {
                if ((kind == 0U && (info == 0U || info == 8U || info == 9U)) || (kind == 1U && (1U << info) <= object.size()) ||
                    (kind == 2U && (info == 2U || info == 3U) && (1U << info) <= object.size()) || (kind == 3U && info == 3U && object.size() >= 8) ||
                    (kind == 8U && info + 1U <= object.size()))
                    return {};
                return std::unexpected("invalid binary plist scalar");
            }
            const bool container = kind == 0xAU || kind == 0xCU || kind == 0xDU;
            if (!container && kind != 4U && kind != 5U && kind != 6U)
                return std::unexpected("unsupported binary plist object type");

            // A dictionary has one key reference and one value reference per entry.
            const auto unitBytes = container ? refWidth * (kind == 0xDU ? 2U : 1U) : (kind == 6U ? 2U : 1U);
            auto       payload   = countedObject(object, info, unitBytes);
            if (!payload)
                return std::unexpected(std::move(payload.error()));
            if (!container) {
                // UTF-16 conversion may allocate up to four bytes per code unit.
                const auto bytes = (payload->size() * (kind == 6U ? 2U : 1U)) + 1U;
                if (bytes > remainingBytes)
                    return std::unexpected("binary plist exceeds expanded byte limit");
                remainingBytes -= bytes;
                return {};
            }

            if (payload->size() / refWidth > remainingObjects)
                return std::unexpected("binary plist exceeds expanded object limit");
            // Revisit shared objects: libplist expands each reference independently.
            for (std::size_t pos = 0; pos < payload->size(); pos += refWidth) {
                if (auto child = visit(bigEndian(payload->subspan(pos, refWidth)), depth + 1U); !child)
                    return child;
            }
            return {};
        }

        std::expected<std::span<const std::uint8_t>, std::string> objectAt(std::uint64_t index) const {
            if (index >= offsets.size() / offsetWidth)
                return std::unexpected("invalid binary plist object reference");
            const auto offset = bigEndian(offsets.subspan(index * offsetWidth, offsetWidth));
            if (offset < 8 || offset >= objects.size())
                return std::unexpected("invalid binary plist object offset");
            return objects.subspan(offset);
        }

        bool keyMatches(std::uint64_t index, std::string_view key) const {
            // libplist compares keys as C strings, even with its sized comparison.
            // Match the full encoded ASCII or UTF-16 key before selecting its value.
            const auto object = objectAt(index);
            if (!object)
                return false;
            const auto kind = object->front() >> 4U;
            if (kind != 5 && kind != 6)
                return false;
            const std::size_t unitBytes = kind == 6 ? 2 : 1;
            const auto        payload   = countedObject(object->subspan(1), object->front() & 0xFU, unitBytes);
            if (!payload || payload->size() / unitBytes != key.size())
                return false;
            for (std::size_t i = 0; i < key.size(); ++i) {
                if (bigEndian(payload->subspan(i * unitBytes, unitBytes)) != static_cast<unsigned char>(key[i]))
                    return false;
            }
            return true;
        }

        std::expected<std::optional<SPlistEntry>, std::string_view> findKey(std::uint64_t index, std::string_view key) const {
            const auto object = objectAt(index);
            if (!object || (object->front() >> 4U) != 0xD)
                return {};
            const auto refs = countedObject(object->subspan(1), object->front() & 0xFU, refWidth * 2);
            if (!refs)
                return {};
            const auto                 valueStart = refs->size() / 2;
            std::optional<SPlistEntry> entry;
            for (std::size_t pos = 0; pos < valueStart; pos += refWidth) {
                if (!keyMatches(bigEndian(refs->subspan(pos, refWidth)), key))
                    continue;
                if (entry)
                    return std::unexpected("duplicate appearance key");
                entry = SPlistEntry{pos / refWidth, bigEndian(refs->subspan(valueStart + pos, refWidth))};
            }
            return entry;
        }
    };

    std::expected<SPlistBudget, std::string> checkBinaryPlist(std::span<const std::uint8_t> bytes) {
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
        if (offsetWidth == 0 || offsetWidth > 8 || refWidth == 0 || refWidth > 8 || table <= 8 || table > end || root >= count || count > (end - table) / offsetWidth)
            return std::unexpected("invalid binary plist object table");
        SPlistBudget budget{bytes.first(table), bytes.subspan(table, count * offsetWidth), offsetWidth, refWidth, root};
        if (auto checked = budget.visit(root, 0); !checked)
            return std::unexpected(std::move(checked.error()));
        return budget;
    }

    using TPlist = std::unique_ptr<std::remove_pointer_t<plist_t>, decltype(&plist_free)>;

    plist_t appearanceValueAt(plist_t dict, std::size_t ordinal) {
        if (plist_get_node_type(dict) != PLIST_DICT)
            return nullptr;

        // libplist retains the binary dictionary's entry order, including duplicates.
        plist_dict_iter raw = nullptr;
        plist_dict_new_iter(dict, &raw);
        const std::unique_ptr<std::remove_pointer_t<plist_dict_iter>, decltype(&plist_dict_free_iter)> iter{raw, plist_dict_free_iter};
        if (!iter)
            return nullptr;
        for (;;) {
            plist_t value = nullptr;
            plist_dict_next_item(dict, iter.get(), nullptr, &value);
            if (!value || ordinal == 0)
                return value;
            --ordinal;
        }
    }

    struct SApplePlist {
        std::unique_ptr<guchar, decltype(&g_free)> bytes;
        SPlistBudget                               framing;
        TPlist                                     tree;
    };

    std::expected<SApplePlist, std::string> parseApplePlist(std::string_view text) {
        std::string encoded;
        for (char c : text) {
            if (!std::string_view{" \t\r\n"}.contains(c))
                encoded += c;
        }
        const auto end = encoded.find_last_not_of('=');
        if (end == std::string::npos || encoded.size() % 4 != 0 || encoded.size() - end - 1 > 2 ||
            std::string_view{encoded}.substr(0, end + 1).find_first_not_of(BASE64) != std::string_view::npos)
            return std::unexpected("invalid base64 data");

        gsize                                      size = 0;
        std::unique_ptr<guchar, decltype(&g_free)> bytes{g_base64_decode(encoded.c_str(), &size), g_free};
        if (!bytes || size < 8 || !std::string_view{reinterpret_cast<const char*>(bytes.get()), size}.starts_with("bplist00"))
            return std::unexpected("expected a binary property list");
        auto checked = checkBinaryPlist(std::span{bytes.get(), size});
        if (!checked)
            return std::unexpected(std::move(checked.error()));
        plist_t    raw    = nullptr;
        const auto status = plist_from_bin(reinterpret_cast<const char*>(bytes.get()), static_cast<std::uint32_t>(size), &raw);
        TPlist     plist{raw, plist_free};
        if (status != PLIST_ERR_SUCCESS || plist_get_node_type(plist.get()) != PLIST_DICT)
            return std::unexpected("invalid binary property list");
        return SApplePlist{std::move(bytes), *checked, std::move(plist)};
    }

    std::expected<Hyprheic::TH24Schedule, std::string> parseSchedule(plist_t plist, std::span<const std::uint32_t> imageIds) {
        const auto table  = plist_dict_get_item(plist, "ti");
        const auto length = plist_array_get_size(table);
        if (length == 0 || length > MAX_ENTRIES)
            return std::unexpected("invalid timetable size");

        constexpr auto         DAY = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::days{1});
        Hyprheic::TH24Schedule result;
        result.reserve(length);
        plist_array_iter raw = nullptr;
        plist_array_new_iter(table, &raw);
        const std::unique_ptr<std::remove_pointer_t<plist_array_iter>, decltype(&plist_array_free_iter)> iterator{raw, plist_array_free_iter};
        for (std::uint32_t i = 0; i < length; ++i) {
            plist_t entry = nullptr;
            if (iterator)
                plist_array_next_item(table, iterator.get(), &entry);
            else // If the iterator could not be allocated, keep the indexed path.
                entry = plist_array_get_item(table, i);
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
    std::expected<TXmpValue, std::string> readAppleField(const Hyprheic::SMetadataBlock& block, std::string_view field) {
        if (block.type != "mime" || block.contentType != "application/rdf+xml" || block.payload.empty())
            return {};
        // Apple's XMP packet may include a trailing NUL outside its XML document.
        std::string_view packet{reinterpret_cast<const char*>(block.payload.data()), block.payload.size()};
        while (packet.ends_with('\0'))
            packet.remove_suffix(1);
        if (packet.empty())
            return {};
        const bool hasHint = packet.contains(APPLE_NS) && packet.contains(field);
        if (packet.size() > MAX_XMP_BYTES) {
            if (hasHint)
                return std::unexpected("XMP packet exceeds schedule size limit");
            return {};
        }
        constexpr auto FLAGS = static_cast<unsigned>(XML_PARSE_NO_XXE) | static_cast<unsigned>(XML_PARSE_NONET) | static_cast<unsigned>(XML_PARSE_NOERROR) |
            static_cast<unsigned>(XML_PARSE_NOWARNING);
        const std::unique_ptr<xmlDoc, decltype(&xmlFreeDoc)> doc{xmlReadMemory(packet.data(), static_cast<int>(packet.size()), nullptr, nullptr, static_cast<int>(FLAGS)),
                                                                 xmlFreeDoc};
        if (!doc || doc->intSubset || doc->extSubset) {
            if (hasHint)
                return std::unexpected("invalid schedule XMP");
            return {};
        }
        TXmpValue value;
        if (!collectAppleField(xmlDocGetRootElement(doc.get()), field, value))
            return std::unexpected("multiple " + std::string{field} + " values");
        return value;
    }
}

Hyprheic::TH24Result Hyprheic::readH24Schedule(std::span<const SMetadataBlock> blocks, std::span<const std::uint32_t> imageIds) {
    std::optional<TH24Schedule> schedule;
    for (const auto& block : blocks) {
        auto value = readAppleField(block, "h24");
        if (!value)
            return std::unexpected(std::move(value.error()));
        if (!*value)
            continue;
        if (schedule)
            return std::unexpected("multiple h24 values");
        auto plist = parseApplePlist(reinterpret_cast<const char*>(value->get()));
        if (!plist)
            return std::unexpected(std::move(plist.error()));
        auto parsed = parseSchedule(plist->tree.get(), imageIds);
        if (!parsed)
            return std::unexpected(std::move(parsed.error()));
        schedule = std::move(*parsed);
    }
    return schedule;
}

std::optional<std::uint32_t> Hyprheic::readAppearanceItem(std::span<const SMetadataBlock> blocks, std::span<const std::uint32_t> imageIds, bool dark) {
    std::optional<std::uint32_t> item;
    for (const std::string_view field : {"apr", "h24"}) {
        bool seen = false;
        for (const auto& block : blocks) {
            auto value = readAppleField(block, field);
            if (!value)
                return {};
            if (!*value)
                continue;
            if (std::exchange(seen, true))
                return {};
            const auto plist = parseApplePlist(reinterpret_cast<const char*>(value->get()));
            if (!plist)
                continue;
            auto map   = plist->tree.get();
            auto index = plist->framing.root;
            if (field == "h24") {
                const auto parent = plist->framing.findKey(index, "ap");
                if (!parent)
                    return {};
                if (!*parent)
                    continue;
                map   = appearanceValueAt(map, (*parent)->ordinal);
                index = (*parent)->valueIndex;
            }
            const auto entry = plist->framing.findKey(index, dark ? "d" : "l");
            if (!entry)
                return {};
            if (!*entry)
                continue;
            const auto still = appearanceValueAt(map, (*entry)->ordinal);
            if (plist_get_node_type(still) != PLIST_INT)
                continue;
            std::uint64_t position = 0;
            plist_get_uint_val(still, &position);
            if (position >= imageIds.size())
                continue;
            if (item && *item != imageIds[position])
                return {};
            item = imageIds[position];
        }
    }
    return item;
}
