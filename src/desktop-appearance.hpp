#pragma once

#include <optional>

namespace Hyprheic {
    enum class eWallpaperAppearance : bool {
        LIGHT,
        DARK,
    };

    // Optional Settings portal query for the wallpaper load worker.
    std::optional<eWallpaperAppearance> readDesktopAppearance();
}
