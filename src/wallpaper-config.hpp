#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace Hyprheic {
    enum class eWallpaperScale : std::uint8_t {
        ZOOM,
        LETTERBOX,
    };

    enum class eWallpaperProgress : std::uint8_t {
        STATIC,
        RANDOM,
        SEQUENTIAL,
        TIME,
    };

    struct SWallpaperSelection {
        std::string               path;
        eWallpaperScale           scale    = eWallpaperScale::ZOOM;
        std::size_t               frame    = 0;
        eWallpaperProgress        progress = eWallpaperProgress::STATIC;
        std::chrono::milliseconds fade{};
        bool                      hasFrame = false;

        bool                      operator==(const SWallpaperSelection&) const = default;
    };

    using TWallpaperSelections = std::map<std::string, SWallpaperSelection, std::less<>>;

    [[nodiscard]] std::filesystem::path selectionConfigPath();
    [[nodiscard]] TWallpaperSelections  readSelections(const std::filesystem::path& file);

    // Update one monitor's selection or throw std::runtime_error without replacing the previous file.
    void saveSelection(std::string_view output, std::string_view path);
    void advanceFrame(const std::filesystem::path& file, const std::string& output, const SWallpaperSelection& expected, std::size_t frame);
}
