#include "../src/wallpaper-select.hpp"

#include <filesystem>
#include <fstream>
#include <gio/gio.h>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string_view>

static void check(bool condition, std::string_view message) {
    if (!condition)
        throw std::logic_error(std::string(message));
}

static void expectError(const auto& action, std::string_view diagnostic) {
    try {
        action();
    } catch (const std::runtime_error& error) {
        check(std::string_view(error.what()).contains(diagnostic), error.what());
        return;
    }
    throw std::logic_error("Expected an error: " + std::string(diagnostic));
}

static std::optional<std::string> response(guint32 code, std::initializer_list<const char*> uris) {
    GVariantBuilder results;
    g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
    if (uris.size())
        g_variant_builder_add(&results, "{sv}", "uris", g_variant_new_strv(uris.begin(), uris.size()));
    g_autoptr(GVariant) reply = g_variant_ref_sink(g_variant_new("(ua{sv})", code, &results));
    return Hyprheic::parseChooserResponse(reply);
}

static void testChooserResponse() {
    check(response(0, {"file:///tmp/Cloud%20%26%20Sky%23%25.HEIC"}) == "/tmp/Cloud & Sky#%.HEIC", "Expected the URI escapes to be decoded exactly once");
    check(response(0, {"file://localhost/tmp/Sky.heic"}) == "/tmp/Sky.heic", "Expected localhost to be a local file");
    check(!response(1, {"file:///tmp/ignored.heic"}), "Expected cancel to ignore even a valid URI");
    expectError([] { response(2, {}); }, "File chooser failed");
    expectError([] { response(0, {}); }, "exactly one");
    expectError([] { response(0, {"file:///tmp/one.heic", "file:///tmp/two.heic"}); }, "exactly one");
    for (const auto* uri : {"file://server/tmp/Sky.heic", "https://example.org/Sky.heic", "file:relative.heic", "file:///tmp/bad%zz.heic", "file:///tmp/bad%00.heic",
                            "file:///tmp/Sky.heic?other", "file:///tmp/Sky.heic#other"})
        expectError([&] { response(0, {uri}); }, "local file");

    g_autoptr(GVariant) malformed = g_variant_ref_sink(g_variant_new("(s)", "accepted"));
    expectError([&] { Hyprheic::parseChooserResponse(malformed); }, "malformed");
}

static void testFocusedOutput() {
    check(Hyprheic::parseFocusedOutput(R"([{"name":"DP-1","focused":false},{"name":"DP-2","focused":true}])") == "DP-2", "Expected the focused output name");
    expectError([] { Hyprheic::parseFocusedOutput(R"([{"name":"DP-1","focused":false}])"); }, "No focused output");
    expectError([] { Hyprheic::parseFocusedOutput(R"([{"name":"DP-1","focused":true},{"name":"DP-2","focused":true}])"); }, "More than one focused output");
    expectError([] { Hyprheic::parseFocusedOutput(R"([{"name":"","focused":true}])"); }, "no name");
    expectError([] { Hyprheic::parseFocusedOutput(R"([{"focused":true}])"); }, "no name");
    expectError([] { Hyprheic::parseFocusedOutput(R"([{"name":"DP-1","focused":"true"}])"); }, "malformed");
    expectError([] { Hyprheic::parseFocusedOutput("not JSON"); }, "malformed");
}

static void testInspection(const std::string& inspector, const std::string& fixture) {
    g_autoptr(GError) error    = nullptr;
    g_autofree char* directory = g_dir_make_tmp("wallpaper-select-XXXXXX", &error);
    if (!directory)
        throw std::runtime_error(error->message);
    struct SCleanup {
        std::filesystem::path directory;
        ~SCleanup() {
            std::error_code ignored;
            std::filesystem::remove_all(directory, ignored);
        }
    } cleanup{directory};
    const auto valid   = (cleanup.directory / "A & B [100%].heic").string();
    const auto invalid = (cleanup.directory / "Not a HEIC.heic").string();
    std::filesystem::copy_file(fixture, valid);
    std::ofstream(invalid) << "not a HEIC";

    const std::string              instance          = "commit_123456_7890";
    const std::vector<std::string> expectedFocusArgs = {"hyprctl", "-i", instance, "-j", "monitors"};
    std::string                    candidate         = valid;
    std::string                    focus             = "DP-2";
    std::vector<std::string>       events;
    const auto                     run = [&](const std::vector<std::string>& argv) -> Hyprheic::TCommandResult {
        if (argv == expectedFocusArgs) {
            events.emplace_back("focus");
            return "[{\"name\":\"" + focus + "\",\"focused\":true}]";
        }
        check(argv == std::vector<std::string>{inspector, candidate}, "Inspector must receive the raw path as its only argument");
        events.emplace_back("inspect");
        focus = "DP-1";
        return Hyprheic::runCommand(argv);
    };
    const auto save = [&](std::string_view output, std::string_view path) {
        check(output == "DP-2" && path == valid, "Save must use the pre-inspection focus and the accepted path");
        events.emplace_back("save");
    };

    g_autofree char* uri = g_filename_to_uri(valid.c_str(), nullptr, nullptr);
    check(uri != nullptr, "Could not construct the fixture URI");
    const auto selected = response(0, {uri});
    const auto result   = Hyprheic::inspectSelection(selected, instance, run, save, inspector);
    check(result && result->saved && result->text.contains("DP-2") && result->text.contains("Dimensions: 65 x 64"), "Expected success to report the output and summary");
    check(events == std::vector<std::string>{"focus", "inspect", "save"}, "Expected focus lookup before inspection and save afterward");

    events.clear();
    const auto cancelled = Hyprheic::inspectSelection(response(1, {uri}), instance, run, save, inspector);
    check(!cancelled && events.empty(), "Cancel must not query focus, inspect, or save");

    expectError([&] { Hyprheic::inspectSelection(selected, "", run, save, inspector); }, "HYPRLAND_INSTANCE_SIGNATURE");
    expectError([&] { Hyprheic::inspectSelection(selected, "0", run, save, inspector); }, "HYPRLAND_INSTANCE_SIGNATURE");
    check(events.empty(), "Missing or numeric instance must not invoke hyprctl");

    const auto failedFocus = [&](const std::vector<std::string>& argv) -> Hyprheic::TCommandResult {
        check(argv == expectedFocusArgs, "Focus failure must not invoke the inspector or retry without an instance");
        events.emplace_back("focus");
        return std::unexpected("could not connect to launching instance");
    };
    expectError([&] { Hyprheic::inspectSelection(selected, instance, failedFocus, save, inspector); }, "could not connect to launching instance");
    check(events == std::vector<std::string>{"focus"}, "Focus failure must not inspect or save");

    events.clear();
    candidate             = invalid;
    const auto rejected   = Hyprheic::inspectSelection(candidate, instance, run, save, inspector);
    const auto diagnostic = Hyprheic::runCommand({inspector, invalid});
    check(!diagnostic && !diagnostic.error().empty() && rejected && !rejected->saved && rejected->text.contains(diagnostic.error()),
          "Failed inspection must show the inspector diagnostic");
    check(events == std::vector<std::string>{"focus", "inspect"}, "Failed inspection must not save");

    candidate             = valid;
    focus                 = "DP-2";
    const auto saveError  = [](std::string_view, std::string_view) { throw std::runtime_error("bad selection config"); };
    const auto failedSave = Hyprheic::inspectSelection(selected, instance, run, saveError, inspector);
    check(failedSave && !failedSave->saved && failedSave->text.contains("DP-2") && failedSave->text.contains("bad selection config") &&
              failedSave->text.contains("Dimensions: 65 x 64"),
          "Failed save must show the error and retain the inspection summary");
}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Usage: wallpaper-select-test <heic-inspect> <primary.heic>\n";
        return 2;
    }
    try {
        testChooserResponse();
        testFocusedOutput();
        testInspection(std::filesystem::absolute(argv[1]).string(), argv[2]);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
