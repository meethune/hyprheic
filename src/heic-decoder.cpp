#include "heic-decoder.hpp"

#include <libheif/heif.h>
#include <libheif/heif_items.h>

#include <algorithm>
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
        return decodeHeicFrame(path, 0);
    }

    std::expected<CDecodedImage, std::string> decodeHeicFrame(const std::filesystem::path& path, std::size_t frame) {
        return CDecodedImage::decodeFrame(path, [frame](std::size_t) { return frame; }, 0);
    }

    std::expected<CDecodedImage, std::string> CDecodedImage::decodeFrame(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame, std::uint64_t maxPixels) try {
        if (path.empty() || path.native().contains('\0'))
            return std::unexpected("Read HEIC: invalid path");
        if (const auto error = heif_init(nullptr); error.code != heif_error_Ok)
            return failure("Initialize libheif", error);
        SLibrarySession                                                   session;
        const std::unique_ptr<heif_context, decltype(&heif_context_free)> context{heif_context_alloc(), heif_context_free};
        if (!context)
            return std::unexpected("Allocate HEIC context: out of memory");
        if (maxPixels != 0) {
            // Apply the cap throughout libheif, including coded inputs of derived images.
            auto& limit = heif_context_get_security_limits(context.get())->max_image_size_pixels;
            limit       = limit == 0 ? maxPixels : std::min(limit, maxPixels);
        }
        if (const auto error = heif_context_read_from_file(context.get(), path.c_str(), nullptr); error.code != heif_error_Ok)
            return failure("Read HEIC", error);

        const auto   imageCount = heif_context_get_number_of_top_level_images(context.get());
        if (imageCount <= 0)
            return std::unexpected("Find primary HEIC image: invalid image count");
        const auto   frame     = selectFrame(static_cast<std::size_t>(imageCount));
        const auto   imageName = frame == 0 ? "primary HEIC image" : "HEIC frame " + std::to_string(frame);

        heif_item_id selectedId = 0;
        heif_item_id primaryId  = 0;
        if (frame != 0) {
            if (std::cmp_greater_equal(frame, imageCount))
                return std::unexpected("Find " + imageName + ": out of range (" + std::to_string(imageCount) + " top-level images)");
            if (const auto error = heif_context_get_primary_image_ID(context.get(), &primaryId); error.code != heif_error_Ok)
                return failure("Find " + imageName + " (could not identify the primary item)", error);

            // libheif supplies stills only, excluding thumbnails, auxiliary images and grid inputs.
            std::vector<heif_item_id> ids(static_cast<std::size_t>(imageCount));
            if (heif_context_get_list_of_top_level_image_IDs(context.get(), ids.data(), imageCount) != imageCount)
                return std::unexpected("Find " + imageName + ": incomplete top-level image list");
            const auto primary = std::ranges::find(ids, primaryId);
            if (primary == ids.end())
                return std::unexpected("Find " + imageName + ": primary item is not in the top-level image list");
            ids.erase(primary);
            std::ranges::sort(ids);
            selectedId = ids[frame - 1];
        }

        heif_image_handle* rawHandle = nullptr;
        const auto         handleError =
            frame == 0 ? heif_context_get_primary_image_handle(context.get(), &rawHandle) : heif_context_get_image_handle(context.get(), selectedId, &rawHandle);
        const std::unique_ptr<heif_image_handle, decltype(&heif_image_handle_release)> handle{rawHandle, heif_image_handle_release};
        if (handleError.code != heif_error_Ok)
            return failure("Find " + imageName, handleError);
        if (!handle)
            return std::unexpected("Find " + imageName + ": missing handle");

        if (frame == 0)
            primaryId = selectedId = heif_image_handle_get_item_id(handle.get());
        if (const auto format = checkHevcImage(context.get(), selectedId, frame == 0); !format) {
            const auto prefix = frame == 0 ? "Read HEIC: " : "Read " + imageName + ": ";
            return std::unexpected(prefix + format.error());
        }
        if (maxPixels != 0 && !fitsPixelBudget(heif_image_handle_get_width(handle.get()), heif_image_handle_get_height(handle.get()), maxPixels))
            return std::unexpected("Decode " + imageName + ": selected dimensions exceed wallpaper pixel budget");

        CDecodedImage result;
        auto&         info = result.m_info;
        info.primaryId     = primaryId;
        info.selectedId    = selectedId;
        info.imageCount    = imageCount;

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

        const auto count = heif_image_handle_get_number_of_metadata_blocks(handle.get(), nullptr);
        if (count < 0 || count > MAX_METADATA_BLOCKS)
            return std::unexpected("Read HEIC metadata: invalid block count");
        std::vector<heif_item_id> ids(static_cast<std::size_t>(count));
        if (count != 0 && heif_image_handle_get_list_of_metadata_block_IDs(handle.get(), nullptr, ids.data(), count) != count)
            return std::unexpected("Read HEIC metadata: incomplete block list");

        auto remaining = MAX_METADATA_BYTES - iccSize;
        for (const auto id : ids) {
            SMetadataBlock block;
            block.id         = id;
            const char* type = heif_image_handle_get_metadata_type(handle.get(), id);
            if (!type)
                return std::unexpected("Read HEIC metadata: missing block type");
            block.type = type;
            if (const char* contentType = heif_image_handle_get_metadata_content_type(handle.get(), id))
                block.contentType = contentType;
            const auto size = heif_image_handle_get_metadata_size(handle.get(), id);
            if (size > remaining)
                return std::unexpected("Read HEIC metadata: total payload exceeds size limit");
            remaining -= size;
            block.payload.resize(size);
            std::uint8_t empty = 0;
            if (const auto error = heif_image_handle_get_metadata(handle.get(), id, size ? block.payload.data() : &empty); error.code != heif_error_Ok)
                return failure("Read HEIC metadata payload", error);
            info.metadata.push_back(std::move(block));
        }
        // The decoded image outlives the file context and holds this init reference.
        result.m_image.get_deleter().ownsLibraryReference = std::exchange(session.active, false);
        return result;
    } catch (const std::bad_alloc&) { return std::unexpected("Decode HEIC: out of memory"); }

    std::expected<SPackedRgba, std::string> decodeHeicWallpaper(const std::filesystem::path& path, std::size_t frame, std::uint64_t maxPixels) {
        return decodeHeicWallpaper(path, [frame](std::size_t) { return frame; }, maxPixels);
    }

    std::expected<SPackedRgba, std::string> decodeHeicWallpaper(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame, std::uint64_t maxPixels) try {
        if (maxPixels == 0)
            return std::unexpected("Decode HEIC wallpaper: pixel budget must be positive");
        auto image = CDecodedImage::decodeFrame(path, selectFrame, std::min(maxPixels, WALLPAPER_MAX_PIXELS));
        if (!image)
            return std::unexpected(std::move(image.error()));

        const auto width = image->width(), height = image->height();
        if (width == 0 || height == 0 || width > std::numeric_limits<std::uint32_t>::max() / 4 || height > std::numeric_limits<std::uint32_t>::max() ||
            height > std::numeric_limits<std::size_t>::max() / (width * 4))
            return std::unexpected("Read HEIC: dimensions exceed upload limits");

        SPackedRgba result{static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), static_cast<std::uint32_t>(width * 4), {}};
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
