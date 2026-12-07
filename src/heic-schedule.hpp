#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace Hyprheic {
    struct SMetadataBlock;

    struct SH24Entry {
        std::chrono::seconds time;
        std::uint32_t        itemId;
    };

    using TH24Schedule = std::vector<SH24Entry>;
    using TH24Result   = std::expected<std::optional<TH24Schedule>, std::string>;

    [[nodiscard]] TH24Result                   readH24Schedule(std::span<const SMetadataBlock> blocks, std::span<const std::uint32_t> imageIds);
    [[nodiscard]] std::optional<std::uint32_t> readAppearanceItem(std::span<const SMetadataBlock> blocks, std::span<const std::uint32_t> imageIds, bool dark);
}
