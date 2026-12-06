#include "../src/wallpaper-outputs.hpp"

#include <iostream>
#include <vector>

int main() {
    using namespace Hyprheic;
    const TWallpaperOutputs  both{"DP-1", "DP-2"}, sourceOnly{"DP-1"};
    TWallpaperOutputs        current;
    std::vector<std::string> dropped;
    const auto               drop = [&](const std::string& name) { dropped.push_back(name); };
    if (reconcileWallpaperOutputs(current, sourceOnly, drop) != std::vector<std::string>{"DP-1"} || current != sourceOnly || !dropped.empty()) {
        std::cerr << "Startup must activate only the independent output\n";
        return 1;
    }
    if (!reconcileWallpaperOutputs(current, sourceOnly, drop).empty() || !dropped.empty()) {
        std::cerr << "Geometry-only changes must not reload wallpapers\n";
        return 1;
    }
    if (reconcileWallpaperOutputs(current, both, drop) != std::vector<std::string>{"DP-2"} || current != both || !dropped.empty()) {
        std::cerr << "Unmirroring must request settings for the returning output only\n";
        return 1;
    }
    if (!reconcileWallpaperOutputs(current, sourceOnly, drop).empty() || current != sourceOnly || dropped != std::vector<std::string>{"DP-2"}) {
        std::cerr << "Entering mirror mode must drop the old wallpaper and invalidate pending work\n";
        return 1;
    }
    return 0;
}
