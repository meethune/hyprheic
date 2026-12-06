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
    bool passed = true;
    passed &= check("wide zoom", wallpaperBox(1600, 1200, 1920, 1080, ZOOM), {0, -180, 1920, 1440});
    passed &= check("wide letterbox", wallpaperBox(1600, 1200, 1920, 1080, LETTERBOX), {240, 0, 1440, 1080});
    passed &= check("portrait zoom", wallpaperBox(1600, 1200, 1080, 1920, ZOOM), {-740, 0, 2560, 1920});
    passed &= check("portrait letterbox", wallpaperBox(1600, 1200, 1080, 1920, LETTERBOX), {0, 555, 1080, 810});
    passed &= check("matched aspect", wallpaperBox(1920, 1080, 2560, 1440, LETTERBOX), {0, 0, 2560, 1440});
    passed &= check("missing output geometry", wallpaperBox(1600, 1200, 0, 1080, ZOOM), {});
    return passed ? 0 : 1;
}
