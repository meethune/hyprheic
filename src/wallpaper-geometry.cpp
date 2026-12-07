#include "wallpaper-geometry.hpp"

#include <algorithm>
#include <cmath>

Hyprheic::SWallpaperBox Hyprheic::wallpaperBox(double imageWidth, double imageHeight, double outputWidth, double outputHeight, eWallpaperScale mode) {
    if (imageWidth <= 0 || imageHeight <= 0 || outputWidth <= 0 || outputHeight <= 0)
        return {};

    const double sx     = outputWidth / imageWidth;
    const double sy     = outputHeight / imageHeight;
    const double scale  = mode == eWallpaperScale::ZOOM ? std::max(sx, sy) : std::min(sx, sy);
    const double width  = imageWidth * scale;
    const double height = imageHeight * scale;
    return {(outputWidth - width) / 2, (outputHeight - height) / 2, width, height};
}

Hyprheic::SWallpaperLayout Hyprheic::wallpaperLayout(double imageWidth, double imageHeight, double outputWidth, double outputHeight, eWallpaperScale mode) {
    if (outputWidth < 1 || outputHeight < 1)
        return {};
    auto             image = wallpaperBox(imageWidth, imageHeight, outputWidth, outputHeight, mode);
    SWallpaperLayout layout{image, {}};
    if (mode != eWallpaperScale::LETTERBOX || image.width <= 0 || image.height <= 0)
        return layout;

    // Use the same pixel boundary for the image and its bars; overlap would blend twice.
    const auto x      = std::clamp(std::round(image.x), 0., outputWidth - 1.);
    const auto y      = std::clamp(std::round(image.y), 0., outputHeight - 1.);
    const auto right  = std::clamp(std::round(image.x + image.width), x + 1., outputWidth);
    const auto bottom = std::clamp(std::round(image.y + image.height), y + 1., outputHeight);
    image.x           = x;
    image.y           = y;
    image.width       = right - image.x;
    image.height      = bottom - image.y;
    layout.image      = image;
    if (image.x > 0 || right < outputWidth)
        layout.bars = {SWallpaperBox{0, 0, image.x, outputHeight}, SWallpaperBox{right, 0, outputWidth - right, outputHeight}};
    else if (image.y > 0 || bottom < outputHeight)
        layout.bars = {SWallpaperBox{0, 0, outputWidth, image.y}, SWallpaperBox{0, bottom, outputWidth, outputHeight - bottom}};
    return layout;
}

float Hyprheic::wallpaperOpacity(std::chrono::steady_clock::duration elapsed, std::chrono::milliseconds duration) {
    if (duration <= std::chrono::milliseconds::zero() || elapsed >= duration)
        return 1.F;
    using TFraction = std::chrono::duration<float>;
    return std::max(0.F, TFraction{elapsed} / TFraction{duration});
}
