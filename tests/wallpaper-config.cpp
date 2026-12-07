#include "../src/wallpaper-config.hpp"

#include <json-glib/json-glib.h>

#include <array>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std::string_view_literals;

namespace Fs = std::filesystem;

static void require(bool condition, std::string_view message) {
    if (!condition)
        throw std::runtime_error(std::string{message});
}

namespace {
    class CTempDirectory {
      public:
        CTempDirectory() {
            GError*                                                error = nullptr;
            const std::unique_ptr<char, decltype(&g_free)>         path{g_dir_make_tmp("hyprheic-selection-XXXXXX", &error), g_free};
            const std::unique_ptr<GError, decltype(&g_error_free)> diagnostic{error, g_error_free};
            if (!path)
                throw std::runtime_error(diagnostic->message);
            directory = path.get();
        }

        ~CTempDirectory() {
            std::error_code error;
            Fs::remove_all(directory, error);
        }

        Fs::path directory;
    };
}

using Selection = std::map<std::string, std::string>;

static Fs::path selectionPath(const Fs::path& base) {
    return base / "hypr/hyprheic/selection.json";
}

static void expectSelection(const Fs::path& base, const Selection& expected) {
    const auto                                                   path = selectionPath(base);
    const std::unique_ptr<JsonParser, decltype(&g_object_unref)> parser{json_parser_new(), g_object_unref};
    json_parser_set_strict(parser.get(), true);
    GError*                                                error  = nullptr;
    const auto                                             loaded = json_parser_load_from_file(parser.get(), path.c_str(), &error);
    const std::unique_ptr<GError, decltype(&g_error_free)> diagnostic{error, g_error_free};
    if (!loaded)
        throw std::runtime_error("Cannot read test selection: " + std::string{diagnostic->message});

    auto* root = json_parser_get_root(parser.get());
    require(root && JSON_NODE_HOLDS_OBJECT(root), "Expected a JSON object");
    auto* object = json_node_get_object(root);
    require(json_object_get_size(object) == expected.size(), "Unexpected number of saved outputs");
    for (const auto& [output, path] : expected) {
        auto* member = json_object_get_member(object, output.c_str());
        require(member && JSON_NODE_HOLDS_OBJECT(member), "Selection is missing or not an object: " + output);
        auto*       entry      = json_node_get_object(member);
        const auto* actualPath = json_object_get_string_member(entry, "path");
        const auto* scale      = json_object_get_string_member(entry, "scale");
        require(actualPath && path == actualPath, "Wrong saved path for " + output);
        require(scale && "zoom"sv == scale, "Wrong default scale");
        require(json_object_has_member(entry, "frame") && json_object_get_int_member(entry, "frame") == 0, "Wrong default frame");
    }
}

static void testOverwrite(const Fs::path& base) {
    require(setenv("XDG_CONFIG_HOME", base.c_str(), 1) == 0, "Cannot set XDG_CONFIG_HOME");
    constexpr auto FIRST = "/Pictures/../wallpapers//français: \"first\" \\u0000\x01.heic";
    Hyprheic::saveSelection("DP-1", FIRST);
    Hyprheic::saveSelection("DP-2", "/old.heic");
    Hyprheic::saveSelection("DP-2", "/new\nwallpaper.heic");
    expectSelection(base, {{"DP-1", FIRST}, {"DP-2", "/new\nwallpaper.heic"}});
}

static void testXdgFallback(const Fs::path& home) {
    const auto config = home / ".config";
    require(unsetenv("XDG_CONFIG_HOME") == 0, "Cannot unset XDG_CONFIG_HOME");
    Hyprheic::saveSelection("DP-1", "/default.heic");
    expectSelection(config, {{"DP-1", "/default.heic"}});

    require(setenv("XDG_CONFIG_HOME", "", 1) == 0, "Cannot set empty XDG_CONFIG_HOME");
    Hyprheic::saveSelection("DP-1", "/empty-fallback.heic");
    expectSelection(config, {{"DP-1", "/empty-fallback.heic"}});

    require(setenv("XDG_CONFIG_HOME", "relative-config", 1) == 0, "Cannot set relative XDG_CONFIG_HOME");
    Hyprheic::saveSelection("DP-2", "/relative-fallback.heic");
    expectSelection(config, {{"DP-1", "/empty-fallback.heic"}, {"DP-2", "/relative-fallback.heic"}});
    require(!Fs::exists("relative-config"), "Relative XDG_CONFIG_HOME was used");
}

static void expectSaveError(std::string_view output, std::string_view path, std::string_view context) {
    try {
        Hyprheic::saveSelection(output, path);
    } catch (const std::runtime_error&) { return; }
    throw std::runtime_error("Unexpected save success: " + std::string{context});
}

static std::string readBytes(const Fs::path& path) {
    std::ifstream file{path, std::ios::binary};
    require(file.is_open(), "Cannot read fixture " + path.string());
    return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

static void writeBytes(const Fs::path& path, std::string_view bytes) {
    std::ofstream file{path, std::ios::binary | std::ios::trunc};
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file.write(bytes.data(), bytes.size());
    file.close();
}

static void testSettings(const Fs::path& base) {
    require(setenv("XDG_CONFIG_HOME", base.c_str(), 1) == 0, "Cannot set XDG_CONFIG_HOME");
    const auto file = selectionPath(base);
    Fs::create_directories(file.parent_path());
    writeBytes(file,
               R"({"DP-1":{"path":"/old.heic","scale":"letterbox","frame":2,"progress":"sequential","fade":5000},)"
               R"("DP-2":"/legacy.heic","DP-3":{"path":"/defaults.heic"},"DP-4":{"path":"/cut.heic","fade":0}})");
    require(Hyprheic::selectionConfigPath() == file, "Reader and writer use different config paths");
    const auto entries = Hyprheic::readSelections(file);
    require(entries.size() == 4, "Wrong number of loaded entries");
    const auto& chosen = entries.at("DP-1");
    require(chosen.fade == std::chrono::milliseconds{5000}, "Maximum fade was not loaded");
    for (const auto output : {"DP-2", "DP-3", "DP-4"})
        require(entries.at(output).fade == std::chrono::milliseconds::zero(), "Omitted or zero fade did not disable fading");
    require(chosen.path == "/old.heic" && chosen.scale == Hyprheic::eWallpaperScale::LETTERBOX && chosen.frame == 2 && chosen.progress == Hyprheic::eWallpaperProgress::SEQUENTIAL,
            "Explicit settings not loaded");
    for (const auto output : {"DP-2", "DP-3"}) {
        const auto& defaults = entries.at(output);
        require(defaults.path == (output == "DP-2"sv ? "/legacy.heic" : "/defaults.heic") && defaults.scale == Hyprheic::eWallpaperScale::ZOOM && defaults.frame == 0 &&
                    defaults.progress == Hyprheic::eWallpaperProgress::STATIC,
                "Legacy or omitted settings did not receive defaults");
    }
    require(Hyprheic::readSelections(base / "missing.json").empty(), "A missing config is not an empty selection");
    Hyprheic::saveSelection("DP-1", "/old.heic");
    auto saved = readBytes(file);
    require(saved.contains(R"("fade":5000)"), "Reselecting the same path lost fade");
    require(saved.contains(R"("scale":"letterbox","frame":2)") && saved.contains(R"("progress":"sequential")"), "Reselecting the same path changed its settings");
    require(saved.contains(R"("DP-2":"/legacy.heic")") && saved.contains(R"("DP-3":{"path":"/defaults.heic"})"), "Reselecting changed another output");
    Hyprheic::saveSelection("DP-1", "/new.heic");
    saved = readBytes(file);
    require(saved.contains(R"("fade":5000)"), "Changing the path lost fade");
    require(saved.contains(R"("path":"/new.heic","scale":"letterbox","progress":"sequential")") && !saved.contains(R"("frame")"),
            "Changing the sequential path did not omit the cursor");
    const auto unseeded = Hyprheic::readSelections(file).at("DP-1");
    Hyprheic::saveSelection("DP-1", "/new.heic");
    require(readBytes(file) == saved, "Reselecting an unseeded path wrote a cursor");
    Hyprheic::advanceFrame(file, "DP-1", unseeded, 0);
    Hyprheic::saveSelection("DP-1", "/new.heic");
    const auto seeded = readBytes(file);
    require(seeded.contains(R"("frame":0)"), "Reselecting lost explicit zero");
    Hyprheic::advanceFrame(file, "DP-1", unseeded, 1);
    require(readBytes(file) == seeded, "A stale unseeded load overwrote explicit zero");
    Hyprheic::advanceFrame(file, "DP-1", Hyprheic::readSelections(file).at("DP-1"), 1);
    const auto advanced = Hyprheic::readSelections(file).at("DP-1");
    require(advanced.frame == 1 && advanced.fade == std::chrono::milliseconds{5000}, "Advancing the frame lost fade or did not save the new index");
}

static void testInvalidInput(const Fs::path& base) {
    require(setenv("XDG_CONFIG_HOME", base.c_str(), 1) == 0, "Cannot set XDG_CONFIG_HOME");
    Hyprheic::saveSelection("DP-1", "/old.heic");
    const auto previous = readBytes(selectionPath(base));
    expectSaveError("", "/new.heic", "empty output name");
    expectSaveError("DP-1", "new.heic", "relative path");
    expectSaveError("DP-1", "/invalid-\xff.heic", "non-UTF-8 path");
    expectSaveError("DP-\xff", "/new.heic", "non-UTF-8 output name");
    expectSaveError("DP-1", "/old.heic\0extra"sv, "embedded NUL in path");
    expectSaveError("DP-1\0extra"sv, "/new.heic", "embedded NUL in output name");
    require(readBytes(selectionPath(base)) == previous, "Invalid input changed the previous selection");
}

static void testInvalidStaticFrame(const Fs::path& base) {
    Fs::create_directories(base);
    const auto file = base / "selection.json";
    for (const auto frame : {"-1", "1.5", "1e0", "\"1\"", "null", "18446744073709551617 \t\r\n"}) {
        writeBytes(file, std::string{R"({"DP-1":{"path":"/old.heic","frame":)"} + frame + "}}");
        const auto entry = Hyprheic::readSelections(file).at("DP-1");
        require(entry.hasFrame && entry.frame == 0, "Invalid frame did not stay present and fall back to 0");
    }
}

static void testNonfiniteFrameAfterWrite(const Fs::path& base) {
    require(setenv("XDG_CONFIG_HOME", base.c_str(), 1) == 0, "Cannot set XDG_CONFIG_HOME");
    const auto file = selectionPath(base);
    Fs::create_directories(file.parent_path());
    constexpr auto INPUT = R"({"DP-1":{"path":"/old.heic","frame":2,"progress":"sequential"},)"
                           R"("DP-2":{"path":"/static.heic","frame":1e9999},"DP-3":{"path":"/nested.heic","frame":[-1e9999]}})"sv;
    for (const bool advance : {false, true}) {
        writeBytes(file, INPUT);
        const auto entries = Hyprheic::readSelections(file);
        require(entries.at("DP-2").frame == 0 && entries.at("DP-3").frame == 0, "Nonfinite static frame did not fall back to 0");
        require(readBytes(file) == INPUT, "Loading invalid static frames changed the config");
        if (advance)
            Hyprheic::advanceFrame(file, "DP-1", entries.at("DP-1"), 3);
        else
            Hyprheic::saveSelection("DP-1", "/new.heic");
        const auto  saved   = Hyprheic::readSelections(file);
        const auto& updated = saved.at("DP-1");
        require(updated.path == (advance ? "/old.heic" : "/new.heic") && updated.frame == (advance ? 3U : 0U), "Write did not update the selected output");
        require(saved.at("DP-2") == entries.at("DP-2") && saved.at("DP-3") == entries.at("DP-3"), "Write changed another output's settings");
    }
}

static void testMalformedConfig(const Fs::path& base) {
    require(setenv("XDG_CONFIG_HOME", base.c_str(), 1) == 0, "Cannot set XDG_CONFIG_HOME");
    const auto file = selectionPath(base);
    Fs::create_directories(file.parent_path());
    for (const auto bytes : {
             "{"sv,
             "[]"sv,
             "{}/* comment */"sv,
             "{\"DP-1\":\"/old\x01.heic\"}"sv,
             R"({"DP-1":"/old.heic",})"sv,
             "{18446744073709551617 \t\r\n:\"/old.heic\"}"sv,
             R"({"DP-1":"/old.heic","DP-\u0031":"/other.heic"})"sv,
             R"({"DP-1":"/old.heic","DP-2":null})"sv,
             R"({"DP-1":{"path":"/old.heic","scale":"stretch"}})"sv,
             R"({"DP-1":{"path":"/old.heic","scale":null}})"sv,
             R"({"DP-1":{"path":"/old.heic","progress":"invalid"}})"sv,
             R"({"DP-1":{"path":"/old.heic","fade":-1}})"sv,
             R"({"DP-1":{"path":"/old.heic","fade":5001}})"sv,
             R"({"DP-1":{"path":"/old.heic","fade":1.0}})"sv,
             R"({"DP-1":{"path":"/old.heic","fade":"10"}})"sv,
             R"({"DP-1":{"path":"/old.heic","fade":true}})"sv,
             R"({"DP-1":{"path":"/old.heic","fade":null}})"sv,
             R"({"DP-1":{"path":"/old.heic","p\u0061th":"/duplicate.heic"}})"sv,
             R"({"DP-1":{"path":"/old.heic","frame":{"x":1e9999,"\u0078":0}}})"sv,
             R"({"DP-1":"relative.heic"})"sv,
             R"({"":"/old.heic"})"sv,
             R"({"DP-1":"/old.heic\u0000extra"})"sv,
             R"({"DP-1\u0000extra":"/old.heic"})"sv,
             "{\"DP-1\":\"/old.heic\"}\0junk"sv,
             "{\"DP-1\":\"/\xff.heic\"}"sv,
         }) {
        writeBytes(file, bytes);
        expectSaveError("DP-1", "/new.heic", bytes);
        require(readBytes(file) == bytes, "Malformed selection was changed");
    }
}

static bool childSucceeded(pid_t child) {
    int   status = 0;
    pid_t result = -1;
    do {
        result = waitpid(child, &status, 0);
    } while (result < 0 && errno == EINTR);
    return result == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

static void testConcurrentSaves(const Fs::path& base) {
    require(setenv("XDG_CONFIG_HOME", base.c_str(), 1) == 0, "Cannot set XDG_CONFIG_HOME");
    Hyprheic::saveSelection("DP-original", "/original.heic");
    Selection            expected{{"DP-original", "/original.heic"}};
    std::array<pid_t, 8> children{};
    for (std::size_t i = 0; i < children.size(); ++i)
        expected.emplace("DP-" + std::to_string(i), "/final-" + std::to_string(i) + ".heic");

    // Closing the last write end starts all children, without sleeps or pipe data.
    int gate[2]{};
    require(pipe(gate) == 0, "Cannot create the concurrency gate");
    bool success = true;
    for (std::size_t i = 0; i < children.size(); ++i) {
        children[i] = fork();
        if (children[i] < 0) {
            success = false;
            break;
        }
        if (children[i] > 0)
            continue;

        close(gate[1]);
        char    byte  = 0;
        ssize_t count = -1;
        do {
            count = read(gate[0], &byte, 1);
        } while (count < 0 && errno == EINTR);
        close(gate[0]);
        try {
            require(count == 0, "Reading the concurrency gate failed");
            const auto output = "DP-" + std::to_string(i);
            for (int round = 0; round < 4; ++round)
                Hyprheic::saveSelection(output, "/round-" + std::to_string(round) + ".heic");
            Hyprheic::saveSelection(output, expected.at(output));
            _exit(0);
        } catch (const std::exception& error) {
            std::cerr << "Concurrent writer " << i << ": " << error.what() << '\n';
            _exit(1);
        }
    }
    close(gate[0]);
    close(gate[1]);
    for (const auto child : children) {
        if (child > 0 && !childSucceeded(child))
            success = false;
    }
    require(success, "A concurrent writer failed");
    expectSelection(base, expected);
}

static void testUnreadableConfig(const Fs::path& base) {
    require(setenv("XDG_CONFIG_HOME", base.c_str(), 1) == 0, "Cannot set XDG_CONFIG_HOME");
    const auto file = selectionPath(base);
    Fs::create_directories(file.parent_path());
    // A dangling symlink must not be mistaken for a missing configuration file.
    Fs::create_symlink("missing.json", file);
    expectSaveError("DP-1", "/new.heic", "dangling selection symlink");
    require(Fs::read_symlink(file) == "missing.json", "Save replaced a dangling symlink");
    Fs::remove(file);

    // A FIFO isn't readable as a selection file even when running as root.
    require(mkfifo(file.c_str(), 0600) == 0, "Cannot create unreadable selection fixture");
    expectSaveError("DP-1", "/new.heic", "selection FIFO");
    require(Fs::is_fifo(Fs::symlink_status(file)), "Save replaced the FIFO");
}

static void testWriteFailure(const Fs::path& base) {
    require(setenv("XDG_CONFIG_HOME", base.c_str(), 1) == 0, "Cannot set XDG_CONFIG_HOME");
    Hyprheic::saveSelection("DP-1", "/old.heic");
    const auto file     = selectionPath(base);
    const auto previous = readBytes(file);

    // Force a short write followed by EFBIG; root is subject to RLIMIT_FSIZE too.
    const pid_t child = fork();
    require(child >= 0, "Cannot fork write-failure test");
    if (child == 0) {
        try {
            const rlimit limit{4, 4};
            require(signal(SIGXFSZ, SIG_IGN) != SIG_ERR && setrlimit(RLIMIT_FSIZE, &limit) == 0, "Cannot limit fixture child writes");
            expectSaveError("DP-1", "/new.heic", "staging write failed");
            _exit(0);
        } catch (const std::exception& error) {
            std::cerr << "Write-failure test: " << error.what() << '\n';
            _exit(1);
        }
    }
    require(childSucceeded(child), "Expected child to report a save error");
    require(readBytes(file) == previous, "Write failure changed the previous selection");
    require(!Fs::exists(file.string() + ".tmp"), "Write failure left a partial staging file");
    Hyprheic::saveSelection("DP-2", "/new.heic");
    expectSelection(base, {{"DP-1", "/old.heic"}, {"DP-2", "/new.heic"}});
}

int main() {
    try {
        const CTempDirectory temp;
        Fs::current_path(temp.directory);
        require(setenv("HOME", temp.directory.c_str(), 1) == 0, "Cannot set HOME");
        testOverwrite(temp.directory / "xdg");
        testSettings(temp.directory / "settings");
        testXdgFallback(temp.directory);
        testInvalidInput(temp.directory / "invalid-input");
        testInvalidStaticFrame(temp.directory / "invalid-static-frame");
        testNonfiniteFrameAfterWrite(temp.directory / "nonfinite-frame-after-write");
        testMalformedConfig(temp.directory / "malformed-config");
        testConcurrentSaves(temp.directory / "concurrent");
        testUnreadableConfig(temp.directory / "unreadable-config");
        testWriteFailure(temp.directory / "write-failure");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
