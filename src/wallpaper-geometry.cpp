#include "wallpaper-geometry.hpp"

#include <algorithm>

Hyprheic::SWallpaperBox Hyprheic::wallpaperBox(double imageWidth, double imageHeight, double outputWidth, double outputHeight, EWallpaperScale mode) {
    if (imageWidth <= 0 || imageHeight <= 0 || outputWidth <= 0 || outputHeight <= 0)
        return {};

    const double sx     = outputWidth / imageWidth;
    const double sy     = outputHeight / imageHeight;
    const double scale  = mode == EWallpaperScale::ZOOM ? std::max(sx, sy) : std::min(sx, sy);
    const double width  = imageWidth * scale;
    const double height = imageHeight * scale;
    return {(outputWidth - width) / 2, (outputHeight - height) / 2, width, height};
}
