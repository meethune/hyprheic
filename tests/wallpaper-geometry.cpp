#include "../src/wallpaper-geometry.hpp"

#include <cmath>
#include <iostream>
#include <string_view>

using Hyprheic::eWallpaperScale;
using Hyprheic::wallpaperBox;

static bool check(std::string_view name, Hyprheic::SWallpaperBox actual, Hyprheic::SWallpaperBox expected) {
    const auto near = [](double a, double b) { return std::abs(a - b) < 1e-8; };
    if (near(actual.x, expected.x) && near(actual.y, expected.y) && near(actual.width, expected.width) && near(actual.height, expected.height))
        return true;
    std::cerr << name << ": got " << actual.x << ',' << actual.y << ' ' << actual.width << 'x' << actual.height << '\n';
    return false;
}

int main() {
    using enum eWallpaperScale;
    using namespace std::chrono_literals;
    bool passed = true;
    passed &= check("wide zoom", wallpaperBox(1600, 1200, 1920, 1080, ZOOM), {0, -180, 1920, 1440});
    passed &= check("wide letterbox", wallpaperBox(1600, 1200, 1920, 1080, LETTERBOX), {240, 0, 1440, 1080});
    passed &= check("portrait zoom", wallpaperBox(1600, 1200, 1080, 1920, ZOOM), {-740, 0, 2560, 1920});
    passed &= check("portrait letterbox", wallpaperBox(1600, 1200, 1080, 1920, LETTERBOX), {0, 555, 1080, 810});
    passed &= check("matched aspect", wallpaperBox(1920, 1080, 2560, 1440, LETTERBOX), {0, 0, 2560, 1440});
    passed &= check("missing output geometry", wallpaperBox(1600, 1200, 0, 1080, ZOOM), {});
    const auto sides = Hyprheic::wallpaperLayout(1600, 1200, 1920, 1080, LETTERBOX);
    passed &= check("left bar", sides.bars[0], {0, 0, 240, 1080});
    passed &= check("right bar", sides.bars[1], {1680, 0, 240, 1080});
    const auto vertical = Hyprheic::wallpaperLayout(1600, 1200, 1080, 1920, LETTERBOX);
    passed &= check("top bar", vertical.bars[0], {0, 0, 1080, 555});
    passed &= check("bottom bar", vertical.bars[1], {0, 1365, 1080, 555});
    const auto zoom = Hyprheic::wallpaperLayout(1600, 1200, 1920, 1080, ZOOM);
    passed &= check("zoom rect", zoom.image, {0, -180, 1920, 1440});
    passed &= check("no zoom bars", zoom.bars[0], {});
    const auto odd = Hyprheic::wallpaperLayout(4, 4, 9, 4, LETTERBOX);
    passed &= check("pixel-aligned image", odd.image, {3, 0, 4, 4});
    passed &= check("pixel-aligned trailing bar", odd.bars[1], {7, 0, 2, 4});
    const auto thin = Hyprheic::wallpaperLayout(8192, 4, 1920, 1080, LETTERBOX);
    passed &= check("subpixel fit keeps a visible row", thin.image, {0, 540, 1920, 1});
    passed &= check("top bar leaves the visible row uncovered", thin.bars[0], {0, 0, 1920, 540});
    passed &= check("bottom bar leaves the visible row uncovered", thin.bars[1], {0, 541, 1920, 539});
    if (Hyprheic::wallpaperOpacity(0ms, 1000ms) != 0.F || Hyprheic::wallpaperOpacity(500ms, 1000ms) != .5F || Hyprheic::wallpaperOpacity(1000ms, 1000ms) != 1.F ||
        Hyprheic::wallpaperOpacity(1200ms, 1000ms) != 1.F || Hyprheic::wallpaperOpacity(0ms, 0ms) != 1.F) {
        std::cerr << "Unexpected crossfade opacity\n";
        passed = false;
    }
    return passed ? 0 : 1;
}
