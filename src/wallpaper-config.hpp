#pragma once

#include <string_view>

namespace Hyprheic {
    // Update one monitor's selection or throw std::runtime_error without replacing the previous file.
    void saveSelection(std::string_view output, std::string_view path);
}
