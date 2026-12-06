#pragma once

#include "wallpaper-config.hpp"

namespace Hyprheic {
    struct SWallpaperBox {
        double x      = 0;
        double y      = 0;
        double width  = 0;
        double height = 0;
    };

    // Output-local transformed pixel coordinates. A zoom box can extend beyond the output.
    [[nodiscard]] SWallpaperBox wallpaperBox(double imageWidth, double imageHeight, double outputWidth, double outputHeight, EWallpaperScale mode);
}
