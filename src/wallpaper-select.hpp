#pragma once

#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

typedef struct _GVariant GVariant;

namespace Hyprheic {
    using TCommandResult = std::expected<std::string, std::string>;
    using TRunCommand    = std::function<TCommandResult(const std::vector<std::string>&)>;
    using TSaveSelection = std::function<void(std::string_view, std::string_view)>;

    struct SSelectionResult {
        bool        saved;
        std::string text;
    };

    std::optional<std::string>      chooseHeic();
    std::optional<std::string>      parseChooserResponse(GVariant* response);
    std::string                     parseFocusedOutput(std::string_view json);
    TCommandResult                  runCommand(const std::vector<std::string>& args);
    std::optional<SSelectionResult> inspectSelection(const std::optional<std::string>& path, std::string_view instance, const TRunCommand& run, const TSaveSelection& save,
                                                     std::string_view inspector = {});
}
