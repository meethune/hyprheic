#pragma once

#include "heic-schedule.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

struct heif_image;

namespace Hyprheic {
    using TSelectHeicFrame = std::function<std::size_t(std::size_t)>;

    struct SMetadataBlock {
        std::uint32_t             id = 0;
        std::string               type;
        std::string               contentType;
        std::vector<std::uint8_t> payload;
    };

    struct SNclxProfile {
        int  primaries = 0;
        int  transfer  = 0;
        int  matrix    = 0;
        bool fullRange = false;
    };

    struct SImageInfo {
        std::uint32_t               primaryId   = 0; // Container's primary item.
        std::uint32_t               selectedId  = 0; // Decoded item; source metadata describes this item.
        int                         imageCount  = 0; // Number of top-level still images.
        std::size_t                 publicFrame = 0;
        std::optional<int>          sourceBitDepth;
        bool                        sourceHasAlpha = false;
        std::vector<std::uint8_t>   iccProfile;
        std::optional<SNclxProfile> nclxProfile;
        std::vector<SMetadataBlock> metadata;
        TH24Result                  schedule;
    };

    struct SPackedRgba {
        std::uint32_t             width  = 0;
        std::uint32_t             height = 0;
        std::uint32_t             stride = 0;
        std::vector<std::uint8_t> rgba;
        std::size_t               publicFrame = 0;
        std::size_t               imageCount  = 0;
        std::uint32_t             selectedId  = 0;
    };

    class CDecodedImage {
      public:
        CDecodedImage(CDecodedImage&&) noexcept                             = default;
        CDecodedImage&                  operator=(CDecodedImage&&) noexcept = default;

        [[nodiscard]] const SImageInfo& info() const;
        [[nodiscard]] std::size_t       width() const;
        [[nodiscard]] std::size_t       height() const;
        [[nodiscard]] std::size_t       stride() const;
        // Applies to the decoded RGBA8 bytes, not the source item metadata.
        [[nodiscard]] bool isPremultipliedAlpha() const;
        // RGBA8, without row padding. Views are valid while the result owns the image.
        [[nodiscard]] std::span<const std::uint8_t> row(std::size_t y) const;

      private:
        CDecodedImage() = default;
        friend std::expected<CDecodedImage, std::string> decodeHeic(const std::filesystem::path& path);
        friend std::expected<CDecodedImage, std::string> decodeHeicFrame(const std::filesystem::path& path, std::size_t frame);
        friend std::expected<SPackedRgba, std::string>   decodeHeicWallpaper(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame, std::uint64_t maxPixels);
        friend std::expected<SPackedRgba, std::string>   decodeHeicWallpaperAtTime(const std::filesystem::path& path, std::chrono::seconds localTime);
        friend std::expected<std::optional<SPackedRgba>, std::string> refreshHeicWallpaperAtTime(const std::filesystem::path& path, std::chrono::seconds localTime,
                                                                                                 std::uint32_t adoptedItem);
        friend std::expected<SPackedRgba, std::string>   decodeHeicWallpaperForAppearance(const std::filesystem::path& path, bool dark);
        static std::expected<CDecodedImage, std::string>              decodeFrame(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame, std::uint64_t maxPixels,
                                                                                  bool inspectSchedule = false, std::optional<std::chrono::seconds> localTime = {},
                                                                                  std::optional<bool> dark = {}, std::optional<std::uint32_t> adoptedItem = {});
        static std::expected<SPackedRgba, std::string> decodeWallpaper(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame, std::uint64_t maxPixels,
                                                                       std::optional<std::chrono::seconds> localTime, std::optional<bool> dark = {},
                                                                       std::optional<std::uint32_t> adoptedItem = {});

        struct SImageDeleter {
            bool ownsLibraryReference = false;
            void operator()(heif_image* image) const noexcept;
        };

        std::unique_ptr<heif_image, SImageDeleter> m_image{nullptr, SImageDeleter{false}};
        SImageInfo                                 m_info;
        const std::uint8_t*                        m_pixels = nullptr;
        std::size_t                                m_width  = 0;
        std::size_t                                m_height = 0;
        std::size_t                                m_stride = 0;
    };

    [[nodiscard]] std::expected<CDecodedImage, std::string> decodeHeic(const std::filesystem::path& path);
    // Frame zero is primary; subsequent frames are the remaining top-level stills in ascending item-ID order.
    [[nodiscard]] std::expected<CDecodedImage, std::string> decodeHeicFrame(const std::filesystem::path& path, std::size_t frame);

    // Supports 8K UHD (7680 x 4320); limits the packed result to 128 MiB.
    inline constexpr std::uint64_t WALLPAPER_MAX_PIXELS = std::uint64_t{1} << 25U;
    // Decodes and composites over black into opaque, tightly packed RGBA8. maxPixels may only tighten the default cap.
    [[nodiscard]] std::expected<SPackedRgba, std::string> decodeHeicWallpaper(const std::filesystem::path& path, std::size_t frame, std::uint64_t maxPixels = WALLPAPER_MAX_PIXELS);
    [[nodiscard]] std::expected<SPackedRgba, std::string> decodeHeicWallpaper(const std::filesystem::path& path, const TSelectHeicFrame& selectFrame,
                                                                              std::uint64_t maxPixels = WALLPAPER_MAX_PIXELS);
    [[nodiscard]] std::expected<SPackedRgba, std::string> decodeHeicWallpaperAtTime(const std::filesystem::path& path, std::chrono::seconds localTime);
    // No packed image is returned if this timetable still matches the adopted item in the same source.
    [[nodiscard]] std::expected<std::optional<SPackedRgba>, std::string> refreshHeicWallpaperAtTime(const std::filesystem::path& path, std::chrono::seconds localTime,
                                                                                                    std::uint32_t adoptedItem);
    [[nodiscard]] std::expected<SPackedRgba, std::string> decodeHeicWallpaperForAppearance(const std::filesystem::path& path, bool dark);
}
