#include "../src/wallpaper-select.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <gio/gio.h>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>

static constexpr auto GENERATION = "0123456789abcdeffedcba9876543210";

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
    for (const auto* uri : {
             "file://server/tmp/Sky.heic",
             "https://example.org/Sky.heic",
             "file:relative.heic",
             "file:///tmp/bad%zz.heic",
             "file:///tmp/bad%00.heic",
             "file:///tmp/Sky.heic?other",
             "file:///tmp/Sky.heic#other",
         })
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

static void testInspection(const std::string& self, const std::string& inspector, const std::string& fixture) {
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
    const auto valid   = (cleanup.directory / "A & B [100%].heic \n").string();
    const auto invalid = (cleanup.directory / "Not a HEIC.heic").string();
    std::filesystem::copy_file(fixture, valid);
    std::ofstream(invalid) << "not a HEIC";

    const std::string              instance           = "commit_123456_7890";
    const std::vector<std::string> expectedFocusArgs  = {"hyprctl", "-i", instance, "-j", "monitors"};
    const std::vector<std::string> expectedReloadArgs = {"hyprctl", "-i", instance, "hyprheic", "reload DP-2"};
    std::vector<std::string>       expectedStatusArgs = {"hyprctl", "-i", instance, "hyprheic", "status", std::string{GENERATION} + ":123"};
    std::string                    candidate          = valid;
    std::string                    focus              = "DP-2";
    std::string                    summary;
    Hyprheic::TCommandResult       reloadReply = "queued " + expectedStatusArgs.back() + '\n';
    Hyprheic::TCommandResult       statusReply = "applied\nDP-2\n" + valid + '\n';
    bool                           pollPending = true;
    std::vector<std::string>       events;
    const auto                     run = [&](const std::vector<std::string>& argv, std::optional<Hyprheic::TCommandDeadline> deadline) -> Hyprheic::TCommandResult {
        if (argv == expectedFocusArgs) {
            events.emplace_back("focus");
            return R"([{"name":")" + focus + R"(","focused":true}])";
        }
        if (argv == expectedReloadArgs) {
            events.emplace_back("reload");
            return reloadReply;
        }
        if (argv == expectedStatusArgs) {
            const bool firstPoll = events.back() == "reload";
            events.emplace_back("status");
            if (pollPending)
                return Hyprheic::runCommand({self, "--reply", firstPoll ? "pending\n" : *statusReply}, deadline);
            return statusReply;
        }
        check(argv == std::vector<std::string>{inspector, candidate}, "Inspector must receive the raw path as its only argument");
        events.emplace_back("inspect");
        focus                = "DP-1";
        const auto inspected = Hyprheic::runCommand(argv);
        if (inspected)
            summary = *inspected;
        return inspected;
    };
    const auto save = [&](std::string_view output, std::string_view path) {
        check(output == "DP-2" && path == valid, "Save must use the pre-inspection focus and the accepted path");
        events.emplace_back("save");
    };

    g_autofree char* uri = g_filename_to_uri(valid.c_str(), nullptr, nullptr);
    check(uri != nullptr, "Could not construct the fixture URI");
    const auto selected = response(0, {uri});
    const auto result   = Hyprheic::inspectSelection(selected, instance, run, save, inspector);
    check(events == std::vector<std::string>{"focus", "inspect", "save", "reload", "status", "status"},
          "Expected save before reload and a pending request to be polled on the captured instance/output");
    check(result && result->saved && summary.contains("Dimensions: 65 x 64") && result->text == "Saved selection for DP-2.\nApplied wallpaper on DP-2.\n\n" + summary,
          "Expected exact path confirmation and the full inspector stdout after the separate save and apply results");

    const auto checkOutcome = [&](std::string_view application, bool queued) {
        focus = "DP-2";
        events.clear();
        pollPending         = false;
        const auto checked  = Hyprheic::inspectSelection(selected, instance, run, save, inspector);
        auto       expected = std::vector<std::string>{"focus", "inspect", "save", "reload"};
        if (queued)
            expected.emplace_back("status");
        check(events == expected, "Expected only the captured output's reload and status for a valid request ID");
        check(checked && checked->saved && checked->text == "Saved selection for DP-2.\n" + std::string(application) + "\n\n" + summary, application);
    };
    statusReply = "applied\n" + valid + '\n'; // A path alone cannot confirm the output.
    checkOutcome("Application unavailable: unexpected reload status.", true);
    statusReply = "applied\nDP-1\n" + valid + '\n';
    checkOutcome("Application failed: Hyprheic reported a different output.", true);
    statusReply = "applied\nDP-2\n" + valid; // The reported path is missing its trailing newline.
    checkOutcome("Application failed: Hyprheic reported a different wallpaper path.", true);
    reloadReply = "unknown request\n"; // Hyprctl exits zero for an unregistered command.
    checkOutcome("Application unavailable: the Hyprheic plugin is not loaded.", false);
    reloadReply = std::unexpected("could not connect to launching instance\n");
    checkOutcome("Application unavailable: could not connect to launching instance", false);
    reloadReply = "failed expected a single output name\n";
    checkOutcome("Application failed: expected a single output name", false);
    for (const auto* invalidAck : {"queued \n", "queued 123\n", "queued abc:123\n", "queued 0123456789abcdeffedcba987654321g:123\n"}) {
        reloadReply = invalidAck;
        checkOutcome("Application unavailable: unexpected reload acknowledgment.", false);
    }
    for (const auto* invalidSequence : {"", "0", "01", "+1", "-123", "123 extra", "123\n", "18446744073709551616"}) {
        reloadReply = std::string{"queued "} + GENERATION + ':' + invalidSequence + '\n';
        checkOutcome("Application unavailable: unexpected reload acknowledgment.", false);
    }
    const auto normalToken    = expectedStatusArgs.back();
    expectedStatusArgs.back() = std::string{GENERATION} + ":18446744073709551615";
    reloadReply               = "queued " + expectedStatusArgs.back() + '\n';
    statusReply               = "applied\nDP-2\n" + valid + '\n';
    checkOutcome("Applied wallpaper on DP-2.", true);
    expectedStatusArgs.back() = normalToken;
    reloadReply = "queued " + expectedStatusArgs.back() + '\n';
    statusReply = "failed Could not upload texture.\n";
    checkOutcome("Application failed: Could not upload texture.", true);
    statusReply = "superseded\n";
    checkOutcome("Application superseded by a newer reload.", true);
    statusReply = "unknown\n";
    checkOutcome("Application unavailable: Hyprheic does not recognize the request.", true);
    statusReply = "unknown request\n";
    checkOutcome("Application unavailable: the Hyprheic plugin is not loaded.", true);
    statusReply = "applied\nDP-2\n" + valid.substr(0, valid.size() - 1); // No framing newline.
    checkOutcome("Application unavailable: unexpected reload status.", true);

    events.clear();
    const auto cancelled = Hyprheic::inspectSelection(response(1, {uri}), instance, run, save, inspector);
    check(!cancelled && events.empty(), "Cancel must not query focus, inspect, save, or request application");

    expectError([&] { Hyprheic::inspectSelection(selected, "", run, save, inspector); }, "HYPRLAND_INSTANCE_SIGNATURE");
    expectError([&] { Hyprheic::inspectSelection(selected, "0", run, save, inspector); }, "HYPRLAND_INSTANCE_SIGNATURE");
    check(events.empty(), "Missing or numeric instance must not invoke hyprctl");

    const auto failedFocus = [&](const std::vector<std::string>& argv, std::optional<Hyprheic::TCommandDeadline>) -> Hyprheic::TCommandResult {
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
    check(events == std::vector<std::string>{"focus", "inspect"}, "Failed inspection must not save or request application");

    candidate = valid;
    focus     = "DP-2";
    events.clear();
    const auto saveError = [&](std::string_view, std::string_view) {
        events.emplace_back("save rejected");
        throw std::runtime_error("bad selection config");
    };
    const auto failedSave = Hyprheic::inspectSelection(selected, instance, run, saveError, inspector);
    check(failedSave && !failedSave->saved && failedSave->text.contains("DP-2") && failedSave->text.contains("bad selection config") &&
              failedSave->text.contains("Dimensions: 65 x 64"),
          "Failed save must show the error and retain the inspection summary");
    check(events == std::vector<std::string>{"focus", "inspect", "save rejected"}, "Failed save must not request application");
}

static void testLiteralReloadOutput(const std::string& inspector, const std::string& fixture) {
    const std::string instance = "commit_123456_7890";
    std::string       output   = "-q";
    const auto        run      = [&](const std::vector<std::string>& argv, std::optional<Hyprheic::TCommandDeadline>) -> Hyprheic::TCommandResult {
        if (argv.front() == inspector)
            return Hyprheic::runCommand(argv);
        if (argv.back() == "monitors")
            return R"([{"name":")" + output + R"(","focused":true}])";
        const std::vector<std::string> expected{"hyprctl", "-i", instance, "hyprheic", "reload " + output};
        check(output != "   " && argv == expected, "A flag-like output must travel with reload as one argument so hyprctl preserves it");
        return "unknown request\n";
    };
    for (const auto* name : {"--", "-q"}) {
        output            = name;
        const auto result = Hyprheic::inspectSelection(fixture, instance, run, [](std::string_view, std::string_view) {}, inspector);
        check(result && result->saved && result->text.contains("Saved selection for " + output + '.'), "The output name must not change");
    }
    output               = "   ";
    const auto ambiguous = Hyprheic::inspectSelection(fixture, instance, run, [](std::string_view, std::string_view) {}, inspector);
    check(ambiguous && ambiguous->saved && ambiguous->text.contains("Application failed: the output name cannot be sent to Hyprheic."),
          "An ambiguous output name must not result in an unscoped reload");
}

static void testApplicationTimeouts(const std::string& self, const std::string& inspector, const std::string& fixture) {
    using namespace std::chrono_literals;
    for (const auto hangingCommand : {"reload", "status", "none"}) {
        unsigned int                              polls = 0;
        std::optional<Hyprheic::TCommandDeadline> reloadDeadline;
        const auto                                run = [&](const std::vector<std::string>& argv, std::optional<Hyprheic::TCommandDeadline> deadline) -> Hyprheic::TCommandResult {
            if (argv.front() == inspector)
                return Hyprheic::runCommand(argv);
            if (argv.back() == "monitors")
                return R"([{"name":"DP-2","focused":true}])";
            const auto command = std::string_view{argv.at(4)}.substr(0, argv.at(4).find(' '));
            if (command == "reload") {
                check(deadline.has_value(), "Reload must carry a deadline");
                reloadDeadline = deadline;
            } else if (command == "status") {
                check(reloadDeadline && reloadDeadline == deadline, "Every status subprocess must share the reload deadline");
                ++polls;
            }
            if (command == hangingCommand)
                return Hyprheic::runCommand({self, "--slow-child"}, deadline);
            return command == "reload" ? std::string{"queued "} + GENERATION + ":123\n" : "pending\n";
        };
        const auto start  = std::chrono::steady_clock::now();
        const auto result = Hyprheic::inspectSelection(fixture, "commit_123456_7890", run, [](std::string_view, std::string_view) {}, inspector);
        check(std::chrono::steady_clock::now() - start < 3s, std::string("The overall wait must be bounded even when hyprctl stalls during ") + hangingCommand);
        const bool reloadHung = std::string_view(hangingCommand) == "reload";
        const auto expected =
            reloadHung ? "Application unavailable: the reload request was not acknowledged before the wait expired." : "Application pending: the wait for confirmation expired.";
        check(result && result->saved && result->text.contains(expected), expected);
        check(reloadHung ? polls == 0 : polls > 0, "Only poll an acknowledged request");
        if (std::string_view(hangingCommand) == "none")
            check(polls > 1, "A pending reply must be polled again before the deadline");
    }
}

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--slow-child") {
        std::this_thread::sleep_for(std::chrono::seconds(4));
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--reply") {
        std::cout << argv[2];
        return 0;
    }
    if (argc != 3) {
        std::cerr << "Usage: wallpaper-select-test <heic-inspect> <primary.heic>\n";
        return 2;
    }
    try {
        testChooserResponse();
        testFocusedOutput();
        const auto inspector = std::filesystem::absolute(argv[1]).string();
        const auto self      = std::filesystem::absolute(argv[0]).string();
        testLiteralReloadOutput(inspector, argv[2]);
        testInspection(self, inspector, argv[2]);
        testApplicationTimeouts(self, inspector, argv[2]);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
