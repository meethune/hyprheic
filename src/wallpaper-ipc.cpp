#include "wallpaper-ipc.hpp"

#include <charconv>
#include <system_error>

bool Hyprheic::validReloadOutput(std::string_view output) {
    return !output.empty() && output.find_first_of("/ \t\r\n\v\f") == std::string_view::npos && !output.contains('\0');
}

std::optional<std::uint64_t> Hyprheic::parseRequestSequence(std::string_view sequence) {
    if (sequence.empty() || sequence.front() == '0')
        return std::nullopt;
    std::uint64_t value     = 0;
    const auto [end, error] = std::from_chars(sequence.data(), sequence.data() + sequence.size(), value);
    if (error != std::errc{} || end != sequence.data() + sequence.size() || value == 0)
        return std::nullopt;
    return value;
}
