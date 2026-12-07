#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace Hyprheic {
    [[nodiscard]] bool                         validReloadOutput(std::string_view output);
    [[nodiscard]] std::optional<std::uint64_t> parseRequestSequence(std::string_view sequence);
}
