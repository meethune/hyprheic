#pragma once

#include <set>
#include <string>
#include <utility>
#include <vector>

namespace Hyprheic {
    using TWallpaperOutputs = std::set<std::string>;

    template <typename TDrop>
    std::vector<std::string> reconcileWallpaperOutputs(TWallpaperOutputs& current, TWallpaperOutputs next, const TDrop& drop) {
        std::vector<std::string> added;
        for (const auto& name : current) {
            if (!next.contains(name))
                drop(name);
        }
        for (const auto& name : next) {
            if (!current.contains(name))
                added.push_back(name);
        }
        current = std::move(next);
        return added;
    }
}
