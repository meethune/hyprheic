#include "heic-decoder.hpp"

#include <libheif/heif.h>
#include <libheif/heif_items.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <limits>
#include <new>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>

static constexpr std::uint32_t heifFourcc(std::uint32_t a, std::uint32_t b, std::uint32_t c, std::uint32_t d) {
    return heif_fourcc(a, b, c, d);
}

static std::expected<void, std::string> checkHevcImage(const heif_context* context, heif_item_id itemId, bool primary) {
    // Bound the number of reference groups and targets examined, including repeated targets.
    constexpr std::size_t     MAX_REFERENCES = std::size_t{128} * 1024;
    constexpr auto            DIMG           = heifFourcc('d', 'i', 'm', 'g');

    std::size_t               remaining = MAX_REFERENCES;
    const auto                notHevc   = primary ? "primary image is not HEVC-coded" : "selected image is not HEVC-coded";
    std::vector<heif_item_id> pending{itemId};
    std::set<heif_item_id>    visited{itemId};
    bool                      hasHevc = false;
    const auto                release = [context](heif_item_id* refs) { heif_release_item_references(context, &refs); };
    while (!pending.empty()) {
        const auto id = pending.back();
        pending.pop_back();
        const auto type = heif_item_get_item_type(context, id);
        if (type == heif_item_type_hvc1) {
            hasHevc = true;
            continue;
        }
        if (type != heif_item_type_grid && type != heifFourcc('i', 'd', 'e', 'n') && type != heifFourcc('i', 'o', 'v', 'l'))
            return std::unexpected(notHevc);

        // Like libheif's decoder, use the first dimg group and check all its inputs.
        for (int index = 0;; ++index) {
            if (remaining == 0)
                return std::unexpected("derived image reference limit exceeded");
            --remaining;
            std::uint32_t                                            referenceType = 0;
            heif_item_id*                                            rawRefs       = nullptr;
            const auto                                               count         = heif_context_get_item_references(context, id, index, &referenceType, &rawRefs);
            const std::unique_ptr<heif_item_id[], decltype(release)> refs{rawRefs, release};
            if (!refs)
                return std::unexpected("derived image is missing its inputs");
            if (count > remaining)
                return std::unexpected("derived image reference limit exceeded");
            remaining -= count;
            if (referenceType != DIMG)
                continue;
            if (count == 0)
                return std::unexpected("derived image is missing its inputs");
            for (const auto input : std::span{refs.get(), count}) {
                if (visited.insert(input).second)
                    pending.push_back(input);
            }
            break;
        }
    }
    if (!hasHevc)
        return std::unexpected(notHevc);
    return {};
}

namespace {
    struct SLibrarySession {
        bool active = true;
        ~SLibrarySession() {
            if (active)
                heif_deinit();
        }
    };

    std::unexpected<std::string> failure(std::string_view operation, heif_error error) {
        return std::unexpected(std::string{operation} + ": " + (error.message ? error.message : "unknown libheif error"));
    }

    // Cap application-owned payloads in addition to libheif's default limits.
    constexpr std::size_t MAX_METADATA_BYTES  = std::size_t{16} * 1024 * 1024;
    constexpr int         MAX_METADATA_BLOCKS = 4096;

    using TImageHandle = std::unique_ptr<heif_image_handle, decltype(&heif_image_handle_release)>;

    std::expected<std::vector<Hyprheic::SMetadataBlock>, std::string> readMetadata(const heif_image_handle* handle, std::size_t remaining, bool xmpOnly = false) {
        const auto* filter = xmpOnly ? "mime" : nullptr;
        const auto  count  = heif_image_handle_get_number_of_metadata_blocks(handle, filter);
        if (count < 0 || count > MAX_METADATA_BLOCKS)
            return std::unexpected("Read HEIC metadata: invalid block count");
        std::vector<heif_item_id> ids(static_cast<std::size_t>(count));
        if (count != 0 && heif_image_handle_get_list_of_metadata_block_IDs(handle, filter, ids.data(), count) != count)
            return std::unexpected("Read HEIC metadata: incomplete block list");
        std::vector<Hyprheic::SMetadataBlock> blocks;
        for (const auto id : ids) {
            const auto* type = heif_image_handle_get_metadata_type(handle, id);
            if (!type)
                return std::unexpected("Read HEIC metadata: missing block type");
            const auto* contentType = heif_image_handle_get_metadata_content_type(handle, id);
            if (xmpOnly && (!contentType || std::string_view{contentType} != "application/rdf+xml"))
                continue;
            const auto size = heif_image_handle_get_metadata_size(handle, id);
            if (size > remaining)
                return std::unexpected("Read HEIC metadata: total payload exceeds size limit");
            remaining -= size;
            Hyprheic::SMetadataBlock block{id, type, contentType ? contentType : "", std::vector<std::uint8_t>(size)};
            std::uint8_t             empty = 0;
            if (const auto error = heif_image_handle_get_metadata(handle, id, size ? block.payload.data() : &empty); error.code != heif_error_Ok)
                return failure("Read HEIC metadata payload", error);
            blocks.push_back(std::move(block));
        }
        return blocks;
    }

    // Use the same open file for libheif and the item-order check. Do not reopen a pathname
    // that may now refer to a different wallpaper, or read the whole image into memory.
    struct SHeicFile {
        std::ifstream     stream;
        std::int64_t      size = 0;

        static SHeicFile& from(void* data) {
            return *static_cast<SHeicFile*>(data);
        }

        static const heif_reader READER;

        bool                     readAt(std::int64_t offset, std::span<std::uint8_t> bytes) {
            return READER.seek(offset, this) == 0 && READER.read(bytes.data(), bytes.size(), this) == 0;
        }
    };

    constexpr heif_reader SHeicFile::READER{
        .reader_api_version = 1,
        .get_position       = [](void* data) -> std::int64_t { return from(data).stream.tellg(); },
        .read =
            [](void* buffer, std::size_t bytes, void* data) {
                if (!std::in_range<std::streamsize>(bytes))
                    return 1;
                return from(data).stream.read(static_cast<char*>(buffer), static_cast<std::streamsize>(bytes)) ? 0 : 1;
            },
        .seek =
            [](std::int64_t position, void* data) {
                auto& file = from(data);
                if (position < 0 || position > file.size)
                    return 1;
                file.stream.clear();
                return file.stream.seekg(position) ? 0 : 1;
            },
        .wait_for_file_size = [](std::int64_t target,
                                 void* data) { return target >= 0 && target <= from(data).size ? heif_reader_grow_status_size_reached : heif_reader_grow_status_size_beyond_eof; },
    };

    std::uint64_t readBoxInteger(std::span<const std::uint8_t> bytes) {
        std::uint64_t value = 0;
        for (const auto byte : bytes)
            value = (value << 8U) | byte;
        return value;
    }

    struct SBox {
        std::uint32_t type;
        std::int64_t  body;
        std::int64_t  end;
    };

    std::optional<SBox> readBox(SHeicFile& file, std::int64_t start, std::int64_t end) {
        std::array<std::uint8_t, 8> bytes{};
        if (end - start < std::ssize(bytes) || !file.readAt(start, bytes))
            return {};
        const auto type = static_cast<std::uint32_t>(readBoxInteger(std::span{bytes}.last<4>()));
        auto       size = readBoxInteger(std::span{bytes}.first<4>());
        auto       head = std::ssize(bytes);
        if (size == 1) {
            if (end - start < 2 * head || !file.readAt(start + head, bytes))
                return {};
            size = readBoxInteger(bytes);
            head *= 2;
        } else if (size == 0)
            size = static_cast<std::uint64_t>(end - start);
        if (std::cmp_less(size, head) || std::cmp_greater(size, end - start))
            return {};
        return SBox{type, start + head, start + static_cast<std::int64_t>(size)};
    }

    std::optional<SBox> findBox(SHeicFile& file, std::int64_t start, std::int64_t end, std::uint32_t type) {
        std::optional<SBox> found;
        for (unsigned scanned = 0; start < end; ++scanned) {
            if (scanned == 4096)
                return {};
            const auto box = readBox(file, start, end);
            if (!box)
                return {};
            if (box->type == type) {
                if (found)
                    return {};
                found = box;
            }
            start = box->end;
        }
        return found;
    }

    std::expected<void, std::string> checkH24ItemOrder(SHeicFile& file, std::span<const heif_item_id> sortedIds) {
        constexpr auto              META = heifFourcc('m', 'e', 't', 'a');
        constexpr auto              IINF = heifFourcc('i', 'i', 'n', 'f');
        constexpr auto              INFE = heifFourcc('i', 'n', 'f', 'e');
        const auto                  meta = findBox(file, 0, file.size, META);
        const auto                  info = meta && meta->end - meta->body >= 4 ? findBox(file, meta->body + 4, meta->end, IINF) : std::nullopt;
        std::array<std::uint8_t, 8> bytes{};
        if (!info || info->end - info->body < 6 || !file.readAt(info->body, std::span{bytes}.first<6>()))
            return std::unexpected("cannot verify top-level image order");
        const auto headerWidth = bytes[0] == 0 ? 6 : 8;
        if (info->end - info->body < headerWidth || (headerWidth == 8 && !file.readAt(info->body, bytes)))
            return std::unexpected("cannot verify top-level image order");
        const auto  entries = readBoxInteger(std::span{bytes}.subspan(4, static_cast<std::size_t>(headerWidth - 4)));
        auto        cursor  = info->body + headerWidth;
        std::size_t matched = 0;
        if (entries > 65'536)
            return std::unexpected("cannot verify top-level image order");
        for (std::uint64_t i = 0; i < entries; ++i) {
            const auto entry = readBox(file, cursor, info->end);
            if (!entry || entry->type != INFE || entry->end - entry->body < 6 || !file.readAt(entry->body, std::span{bytes}.first<6>()))
                return std::unexpected("cannot verify top-level image order");
            const auto version = bytes[0];
            if (version > 3 || (version == 3 && (entry->end - entry->body < 8 || !file.readAt(entry->body, bytes))))
                return std::unexpected("cannot verify top-level image order");
            const auto id = static_cast<heif_item_id>(readBoxInteger(std::span{bytes}.subspan(4, version == 3 ? 4U : 2U)));
            if (std::ranges::binary_search(sortedIds, id)) {
                if (matched == sortedIds.size() || id != sortedIds[matched])
                    return std::unexpected("ambiguous top-level image order");
                ++matched;
            }
            cursor = entry->end;
        }
        if (cursor != info->end || matched != sortedIds.size())
            return std::unexpected("cannot verify top-level image order");
        return {};
    }

    std::expected<void, std::string> checkAuthoredOrder(SHeicFile& file, std::span<const heif_item_id> ids) {
        const auto position = SHeicFile::READER.get_position(&file);
        const auto order    = checkH24ItemOrder(file, ids);
        if (SHeicFile::READER.seek(position, &file) != 0)
            return std::unexpected("cannot restore HEIC reader position");
        return order;
    }

    std::optional<std::vector<heif_item_id>> sortedStillIds(heif_context* context, int imageCount) {
        // libheif excludes thumbnails, auxiliary images and grid inputs.
        std::vector<heif_item_id> ids(static_cast<std::size_t>(imageCount));
        if (heif_context_get_list_of_top_level_image_IDs(context, ids.data(), imageCount) != imageCount)
            return std::nullopt;
        std::ranges::sort(ids);
        return ids;
    }

    bool removePrimaryStill(std::vector<heif_item_id>& ids, heif_item_id primaryId) {
        const auto primary = std::ranges::find(ids, primaryId);
        if (primary == ids.end())
            return false;
        ids.erase(primary);
        return true;
    }

    Hyprheic::TH24Result readContainerSchedule(heif_context* context, SHeicFile& file, std::span<const Hyprheic::SMetadataBlock> metadata, int imageCount) {
        if (std::ranges::none_of(metadata, [](const auto& block) { return block.contentType == "application/rdf+xml"; }))
            return {};
        const auto ids = sortedStillIds(context, imageCount);
        if (!ids)
            return std::unexpected("incomplete top-level image list");
        // Accept h24 indices only where item-info order and numeric order agree.
        auto schedule = Hyprheic::readH24Schedule(metadata, *ids);
        if (schedule && *schedule) {
            if (const auto order = checkAuthoredOrder(file, *ids); !order)
                return std::unexpected(order.error());
        }
        return schedule;
    }

    struct SAppearanceFrame {
        std::size_t  publicFrame;
        heif_item_id itemId;
    };

    std::optional<SAppearanceFrame> appearanceFrame(heif_context* context, SHeicFile& file, int imageCount, bool dark) {
        heif_image_handle* raw   = nullptr;
        const auto         error = heif_context_get_primary_image_handle(context, &raw);
        const TImageHandle primary{raw, heif_image_handle_release};
        if (error.code != heif_error_Ok || !primary)
            return std::nullopt;
        const auto metadata = readMetadata(primary.get(), MAX_METADATA_BYTES, true);
        if (!metadata || metadata->empty())
            return std::nullopt;
        auto ids = sortedStillIds(context, imageCount);
        if (!ids)
            return std::nullopt;
        const auto item = Hyprheic::readAppearanceItem(*metadata, *ids, dark);
        if (!item || !checkAuthoredOrder(file, *ids))
            return std::nullopt;
        const auto primaryId = heif_image_handle_get_item_id(primary.get());
        if (*item == primaryId || !removePrimaryStill(*ids, primaryId))
            return std::nullopt;
        const auto frame = static_cast<std::size_t>(std::ranges::find(*ids, *item) - ids->begin()) + 1;
        return SAppearanceFrame{frame, *item};
    }
}

static bool fitsPixelBudget(int width, int height, std::uint64_t maxPixels) {
    return width > 0 && height > 0 && static_cast<std::uint64_t>(width) <= maxPixels / static_cast<std::uint64_t>(height);
}

namespace Hyprheic {
    void CDecodedImage::SImageDeleter::operator()(heif_image* image) const noexcept {
        heif_image_release(image);
        if (ownsLibraryReference)
            heif_deinit();
    }

    const SImageInfo& CDecodedImage::info() const {
        return m_info;
    }
    std::size_t CDecodedImage::width() const {
        return m_width;
    }
    std::size_t CDecodedImage::height() const {
        return m_height;
    }
    std::size_t CDecodedImage::stride() const {
        return m_stride;
    }
    bool CDecodedImage::isPremultipliedAlpha() const {
        return m_image && heif_image_is_premultiplied_alpha(m_image.get()) != 0;
    }

    std::span<const std::uint8_t> CDecodedImage::row(std::size_t y) const {
        if (!m_image || y >= m_height)
            return {};
        return {m_pixels + (y * m_stride), m_width * 4};
    }

    std::expected<CDecodedImage, std::string> decodeHeic(const std::filesystem::path& path) {
        return CDecodedImage::decodeFrame(path, [](std::size_t) { return 0; }, 0, true);
    }

    std::expected<CDecodedImage, std::string> decodeHeicFrame(const std::filesystem::path& path, std::size_t frame) {
        return CDecodedImage::decodeFrame(path, [frame](std::size_t) { return frame; }, 0);
    }

    std::expected<CDecodedImage, std::string> CDecodedImage::decodeFrame(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame, std::uint64_t maxPixels,
                                                                         bool inspectSchedule, std::optional<std::chrono::seconds> localTime, std::optional<bool> dark,
                                                                         std::optional<std::uint32_t> adoptedItem) try {
        if (path.empty() || path.native().contains('\0'))
            return std::unexpected("Read HEIC: invalid path");
        if (const auto error = heif_init(nullptr); error.code != heif_error_Ok)
            return failure("Initialize libheif", error);
        SLibrarySession                                                   session;
        SHeicFile                                                         file;
        const std::unique_ptr<heif_context, decltype(&heif_context_free)> context{heif_context_alloc(), heif_context_free};
        if (!context)
            return std::unexpected("Allocate HEIC context: out of memory");
        if (maxPixels != 0) {
            // Apply the cap throughout libheif, including coded inputs of derived images.
            auto& limit = heif_context_get_security_limits(context.get())->max_image_size_pixels;
            limit       = limit == 0 ? maxPixels : std::min(limit, maxPixels);
        }
        const auto useReader = inspectSchedule || localTime || dark;
        if (useReader) {
            file.stream.open(path, std::ios::binary | std::ios::ate);
            file.size = file.stream.tellg();
            if (file.size < 0 || !file.stream.seekg(0))
                return std::unexpected("Read HEIC: could not open or seek file");
        }
        const auto error =
            useReader ? heif_context_read_from_reader(context.get(), &SHeicFile::READER, &file, nullptr) : heif_context_read_from_file(context.get(), path.c_str(), nullptr);
        if (error.code != heif_error_Ok)
            return failure("Read HEIC", error);

        const auto imageCount = heif_context_get_number_of_top_level_images(context.get());
        if (imageCount <= 0)
            return std::unexpected("Find primary HEIC image: invalid image count");
        const auto   appearance = !localTime && dark ? appearanceFrame(context.get(), file, imageCount, *dark) : std::nullopt;
        const auto   frame      = localTime || dark ? (appearance ? appearance->publicFrame : 0) : selectFrame(static_cast<std::size_t>(imageCount));
        const auto   imageName  = localTime ? "h24 HEIC still" : (frame == 0 ? "primary HEIC image" : "HEIC frame " + std::to_string(frame));

        heif_item_id selectedId = 0;
        heif_item_id primaryId  = 0;
        if (localTime) {
            heif_image_handle* rawPrimary = nullptr;
            const auto         error      = heif_context_get_primary_image_handle(context.get(), &rawPrimary);
            const TImageHandle primary{rawPrimary, heif_image_handle_release};
            if (error.code != heif_error_Ok)
                return failure("Find h24 primary image", error);
            if (!primary)
                return std::unexpected("Read h24 schedule: no primary image");
            primaryId     = heif_image_handle_get_item_id(primary.get());
            auto metadata = readMetadata(primary.get(), MAX_METADATA_BYTES, true);
            if (!metadata)
                return std::unexpected("Read h24 schedule: " + metadata.error());
            auto schedule = readContainerSchedule(context.get(), file, *metadata, imageCount);
            if (!schedule)
                return std::unexpected("Read h24 schedule: " + schedule.error());
            if (!*schedule)
                return std::unexpected("Read h24 schedule: no supported timetable");
            const auto& entries = **schedule;
            const auto  next    = std::ranges::upper_bound(entries, *localTime, {}, &SH24Entry::time);
            selectedId          = next == entries.begin() ? entries.back().itemId : std::prev(next)->itemId;
            if (adoptedItem == selectedId)
                return CDecodedImage{};
        } else if (frame != 0) {
            if (std::cmp_greater_equal(frame, imageCount))
                return std::unexpected("Find " + imageName + ": out of range (" + std::to_string(imageCount) + " top-level images)");
            if (const auto error = heif_context_get_primary_image_ID(context.get(), &primaryId); error.code != heif_error_Ok)
                return failure("Find " + imageName + " (could not identify the primary item)", error);

            if (appearance)
                selectedId = appearance->itemId;
            else {
                auto ids = sortedStillIds(context.get(), imageCount);
                if (!ids)
                    return std::unexpected("Find " + imageName + ": incomplete top-level image list");
                if (!removePrimaryStill(*ids, primaryId))
                    return std::unexpected("Find " + imageName + ": primary item is not in the top-level image list");
                selectedId = (*ids)[frame - 1];
            }
        }

        heif_image_handle* rawHandle = nullptr;
        const auto         handleError =
            !localTime && frame == 0 ? heif_context_get_primary_image_handle(context.get(), &rawHandle) : heif_context_get_image_handle(context.get(), selectedId, &rawHandle);
        const TImageHandle handle{rawHandle, heif_image_handle_release};
        if (handleError.code != heif_error_Ok)
            return failure("Find " + imageName, handleError);
        if (!handle)
            return std::unexpected("Find " + imageName + ": missing handle");

        if (!localTime && frame == 0)
            primaryId = selectedId = heif_image_handle_get_item_id(handle.get());
        if (const auto format = checkHevcImage(context.get(), selectedId, selectedId == primaryId); !format) {
            const auto prefix = !localTime && frame == 0 ? "Read HEIC: " : "Read " + imageName + ": ";
            return std::unexpected(prefix + format.error());
        }
        if (maxPixels != 0 && !fitsPixelBudget(heif_image_handle_get_width(handle.get()), heif_image_handle_get_height(handle.get()), maxPixels))
            return std::unexpected("Decode " + imageName + ": selected dimensions exceed wallpaper pixel budget");

        CDecodedImage result;
        auto&         info = result.m_info;
        info.primaryId     = primaryId;
        info.selectedId    = selectedId;
        info.imageCount    = imageCount;
        info.publicFrame   = frame;

        if (const auto depth = heif_image_handle_get_luma_bits_per_pixel(handle.get()); depth > 0)
            info.sourceBitDepth = depth;
        info.sourceHasAlpha = heif_image_handle_has_alpha_channel(handle.get()) != 0;

        const std::unique_ptr<heif_decoding_options, decltype(&heif_decoding_options_free)> options{heif_decoding_options_alloc(), heif_decoding_options_free};
        if (!options)
            return std::unexpected("Allocate HEIC decoding options: out of memory");
        options->strict_decoding = 1;
        heif_image* rawImage     = nullptr;
        const auto  decodeError  = heif_decode_image(handle.get(), &rawImage, heif_colorspace_RGB, heif_chroma_interleaved_RGBA, options.get());
        result.m_image.reset(rawImage);
        if (decodeError.code != heif_error_Ok)
            return failure("Decode " + imageName, decodeError);
        if (!result.m_image)
            return std::unexpected("Decode " + imageName + ": missing decoded image");

        constexpr auto CHANNEL = heif_channel_interleaved;
        const auto     width   = heif_image_get_width(rawImage, CHANNEL);
        const auto     height  = heif_image_get_height(rawImage, CHANNEL);
        result.m_pixels        = heif_image_get_plane_readonly2(rawImage, CHANNEL, &result.m_stride);
        if (!result.m_pixels || width <= 0 || height <= 0 || heif_image_get_chroma_format(rawImage) != heif_chroma_interleaved_RGBA ||
            heif_image_get_bits_per_pixel(rawImage, CHANNEL) != 32 || std::cmp_greater(width, result.m_stride / 4) ||
            result.m_stride > std::numeric_limits<std::ptrdiff_t>::max() / static_cast<std::size_t>(height))
            return std::unexpected("Decode " + imageName + ": invalid RGBA8 plane");
        result.m_width  = static_cast<std::size_t>(width);
        result.m_height = static_cast<std::size_t>(height);
        if (maxPixels != 0 && !fitsPixelBudget(width, height, maxPixels))
            return std::unexpected("Decode " + imageName + ": decoded dimensions exceed wallpaper pixel budget");

        const auto iccSize = heif_image_handle_get_raw_color_profile_size(handle.get());
        if (iccSize > MAX_METADATA_BYTES)
            return std::unexpected("Read HEIC color profile: profile exceeds metadata size limit");
        if (iccSize != 0) {
            info.iccProfile.resize(iccSize);
            if (const auto error = heif_image_handle_get_raw_color_profile(handle.get(), info.iccProfile.data()); error.code != heif_error_Ok)
                return failure("Read HEIC ICC profile", error);
        }
        heif_color_profile_nclx*                                                                rawNclx   = nullptr;
        const auto                                                                              nclxError = heif_image_handle_get_nclx_color_profile(handle.get(), &rawNclx);
        const std::unique_ptr<heif_color_profile_nclx, decltype(&heif_nclx_color_profile_free)> nclx{rawNclx, heif_nclx_color_profile_free};
        if (nclxError.code == heif_error_Ok && nclx)
            info.nclxProfile = SNclxProfile{nclx->color_primaries, nclx->transfer_characteristics, nclx->matrix_coefficients, nclx->full_range_flag != 0};
        else if (nclxError.code != heif_error_Color_profile_does_not_exist)
            return failure("Read HEIC NCLX profile", nclxError);

        auto metadata = readMetadata(handle.get(), MAX_METADATA_BYTES - iccSize);
        if (!metadata)
            return std::unexpected(std::move(metadata.error()));
        info.metadata = std::move(*metadata);
        if (inspectSchedule)
            info.schedule = readContainerSchedule(context.get(), file, info.metadata, imageCount);
        // The decoded image outlives the file context and holds this init reference.
        result.m_image.get_deleter().ownsLibraryReference = std::exchange(session.active, false);
        return result;
    } catch (const std::bad_alloc&) { return std::unexpected("Decode HEIC: out of memory"); }

    std::expected<SPackedRgba, std::string> decodeHeicWallpaper(const std::filesystem::path& path, std::size_t frame, std::uint64_t maxPixels) {
        return decodeHeicWallpaper(path, [frame](std::size_t) { return frame; }, maxPixels);
    }

    std::expected<SPackedRgba, std::string> decodeHeicWallpaper(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame, std::uint64_t maxPixels) {
        return CDecodedImage::decodeWallpaper(path, selectFrame, maxPixels, std::nullopt);
    }

    std::expected<SPackedRgba, std::string> decodeHeicWallpaperAtTime(const std::filesystem::path& path, std::chrono::seconds localTime) {
        return CDecodedImage::decodeWallpaper(path, {}, WALLPAPER_MAX_PIXELS, localTime);
    }

    std::expected<std::optional<SPackedRgba>, std::string> refreshHeicWallpaperAtTime(const std::filesystem::path& path, std::chrono::seconds localTime,
                                                                                      std::uint32_t adoptedItem) {
        auto image = CDecodedImage::decodeWallpaper(path, {}, WALLPAPER_MAX_PIXELS, localTime, {}, adoptedItem);
        if (!image)
            return std::unexpected(std::move(image.error()));
        if (image->rgba.empty())
            return std::nullopt;
        return std::move(*image);
    }

    std::expected<SPackedRgba, std::string> decodeHeicWallpaperForAppearance(const std::filesystem::path& path, bool dark) {
        return CDecodedImage::decodeWallpaper(path, {}, WALLPAPER_MAX_PIXELS, {}, dark);
    }

    std::expected<SPackedRgba, std::string> CDecodedImage::decodeWallpaper(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame, std::uint64_t maxPixels,
                                                                           std::optional<std::chrono::seconds> localTime, std::optional<bool> dark,
                                                                           std::optional<std::uint32_t> adoptedItem) try {
        if (maxPixels == 0)
            return std::unexpected("Decode HEIC wallpaper: pixel budget must be positive");
        auto image = decodeFrame(path, selectFrame, std::min(maxPixels, WALLPAPER_MAX_PIXELS), false, localTime, dark, adoptedItem);
        if (!image)
            return std::unexpected(std::move(image.error()));
        if (adoptedItem && !image->m_image)
            return SPackedRgba{};

        const auto width = image->width(), height = image->height();
        if (width == 0 || height == 0 || width > std::numeric_limits<std::uint32_t>::max() / 4 || height > std::numeric_limits<std::uint32_t>::max() ||
            height > std::numeric_limits<std::size_t>::max() / (width * 4))
            return std::unexpected("Read HEIC: dimensions exceed upload limits");

        SPackedRgba result{
            .width       = static_cast<std::uint32_t>(width),
            .height      = static_cast<std::uint32_t>(height),
            .stride      = static_cast<std::uint32_t>(width * 4),
            .rgba        = {},
            .publicFrame = image->info().publicFrame,
            .imageCount  = static_cast<std::size_t>(image->info().imageCount),
            .selectedId  = image->info().selectedId,
        };
        result.rgba.reserve(result.stride * height);
        for (std::size_t y = 0; y < height; ++y) {
            const auto row = image->row(y);
            result.rgba.insert(result.rgba.end(), row.begin(), row.end());
        }

        const bool premultiplied = image->isPremultipliedAlpha();
        for (std::size_t offset = 0; offset < result.rgba.size(); offset += 4) {
            const auto alpha = result.rgba[offset + 3];
            if (alpha == 255)
                continue;
            if (!premultiplied) {
                for (std::size_t channel = 0; channel < 3; ++channel)
                    result.rgba[offset + channel] = ((result.rgba[offset + channel] * alpha) + 127) / 255;
            }
            result.rgba[offset + 3] = 255;
        }
        return result;
    } catch (const std::bad_alloc&) { return std::unexpected("Pack HEIC wallpaper: out of memory"); }
}
