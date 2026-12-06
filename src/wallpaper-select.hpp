#pragma once

#include <glib.h>

#include <chrono>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Hyprheic {
    using TCommandResult   = std::expected<std::string, std::string>;
    using TCommandDeadline = std::chrono::steady_clock::time_point;
    using TRunCommand      = std::function<TCommandResult(const std::vector<std::string>&, std::optional<TCommandDeadline>)>;
    using TSaveSelection   = std::function<void(std::string_view, std::string_view)>;

    struct SSelectionResult {
        bool        saved;
        std::string text;
    };

    std::optional<std::string>      chooseHeic();
    std::optional<std::string>      parseChooserResponse(GVariant* response);
    std::string                     parseFocusedOutput(std::string_view json);
    TCommandResult                  runCommand(const std::vector<std::string>& args, std::optional<TCommandDeadline> deadline = std::nullopt);
    std::optional<SSelectionResult> inspectSelection(const std::optional<std::string>& path, std::string_view instance, const TRunCommand& run, const TSaveSelection& save,
                                                     std::string_view inspector = {});
}
