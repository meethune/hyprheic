#pragma once

#include "wallpaper-config.hpp"
#include <array>

namespace Hyprheic {
    struct SWallpaperBox {
        double x      = 0;
        double y      = 0;
        double width  = 0;
        double height = 0;
    };

    // Output-local transformed pixel coordinates. A zoom box can extend beyond the output.
    [[nodiscard]] SWallpaperBox wallpaperBox(double imageWidth, double imageHeight, double outputWidth, double outputHeight, eWallpaperScale mode);

    struct SWallpaperLayout {
        SWallpaperBox                image;
        std::array<SWallpaperBox, 2> bars;
    };

    [[nodiscard]] SWallpaperLayout wallpaperLayout(double imageWidth, double imageHeight, double outputWidth, double outputHeight, eWallpaperScale mode);
    [[nodiscard]] float            wallpaperOpacity(std::chrono::steady_clock::duration elapsed, std::chrono::milliseconds duration);
}
