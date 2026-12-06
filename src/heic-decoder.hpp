#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

struct heif_image;

namespace Hyprheic {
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
        std::uint32_t               primaryId  = 0;
        int                         imageCount = 0;
        std::optional<int>          sourceBitDepth;
        bool                        sourceHasAlpha = false;
        std::vector<std::uint8_t>   iccProfile;
        std::optional<SNclxProfile> nclxProfile;
        std::vector<SMetadataBlock> metadata;
    };

    class CDecodedImage {
      public:
        CDecodedImage(CDecodedImage&&) noexcept                             = default;
        CDecodedImage&                  operator=(CDecodedImage&&) noexcept = default;

        [[nodiscard]] const SImageInfo& info() const;
        [[nodiscard]] std::size_t       width() const;
        [[nodiscard]] std::size_t       height() const;
        [[nodiscard]] std::size_t       stride() const;
        // RGBA8, without row padding. Views are valid while the result owns the image.
        [[nodiscard]] std::span<const std::uint8_t> row(std::size_t y) const;

      private:
        CDecodedImage() = default;
        friend std::expected<CDecodedImage, std::string> decodeHeic(const std::filesystem::path& path);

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
}
