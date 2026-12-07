#include <atomic>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>

#include "../src/wallpaper-load.hpp"

#include <poll.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <cerrno>
#include <cstdlib>
#include <fstream>

static void require(bool condition, std::string_view message) {
    if (!condition)
        throw std::runtime_error(std::string{message});
}

namespace {
    struct SFiles {
        std::filesystem::path directory;

        explicit SFiles(const char* fixture) {
            auto pattern = (std::filesystem::temp_directory_path() / "hyprheic-load-test-XXXXXX").string();
            if (!mkdtemp(pattern.data()))
                throw std::runtime_error("mkdtemp failed");
            directory = pattern;
            std::filesystem::copy_file(fixture, wallpaper());
        }

        ~SFiles() {
            std::error_code error;
            std::filesystem::remove_all(directory, error);
        }

        std::filesystem::path settings() const {
            return directory / "selection.json";
        }

        std::filesystem::path wallpaper() const {
            return directory / " wallpaper.heic \n";
        }

        void write(std::string_view json) const {
            std::ofstream file{settings()};
            file.exceptions(std::ios::badbit | std::ios::failbit);
            file << json;
        }

        std::string entry(std::string_view fields = R"(,"frame":1)") const {
            return R"({"path":")" + (directory / " wallpaper.heic ").string() + R"(\n","scale":"letterbox")" + std::string{fields} + '}';
        }
    };
}

static std::string queue(Hyprheic::CWallpaperLoader& loader, std::string_view command, const std::vector<std::string>& outputs = {"DP-1", "DP-2"}) {
    constexpr auto DELIMITER = 7 + 32;
    const auto     response  = loader.command(command, outputs);
    require(response.starts_with("queued ") && response.size() > DELIMITER + 1 && response[DELIMITER] == ':' && response.find_first_not_of("0123456789abcdef", 7) == DELIMITER &&
                response[DELIMITER + 1] != '0' && response.find_first_not_of("0123456789", DELIMITER + 1) == std::string::npos,
            "reload did not return a generation-qualified request token: " + response);
    return "hyprheic status " + response.substr(7);
}

static void waitReady(Hyprheic::CWallpaperLoader& loader) {
    pollfd fd{loader.fd(), POLLIN, 0};
    require(poll(&fd, 1, 3000) == 1 && (static_cast<unsigned int>(fd.revents) & static_cast<unsigned int>(POLLIN)) != 0U, "worker did not signal readiness");
}

static void expectFrame(const std::optional<Hyprheic::SDecodedWallpaper>& image, std::size_t frame) {
    require(image && !image->rgba.empty() && image->rgba.front() == (frame == 0 ? 255 : 0), "Wrong frame pixels");
}

using Hyprheic::eWallpaperDiagnostic;
using Hyprheic::SWallpaperApplyResult;

static void staticFrames(const SFiles& files) {
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    for (const auto& [fields, frame] : {
             std::pair{R"(,"frame":1)", 1U},
             std::pair{R"(,"progress":"static","frame":2)", 0U},
             std::pair{R"(,"frame":"1")", 0U},
             std::pair{"", 0U},
         }) {
        files.write("{\"DP-1\":" + files.entry(fields) + '}');
        const auto status = queue(loader, "hyprheic reload DP-1");
        waitReady(loader);
        const auto error = loader.dispatchReady([frame](const auto&, const auto& image) -> SWallpaperApplyResult {
            expectFrame(image, frame);
            return {};
        });
        require(!error, "Static load failed");
        require(loader.command(status, {}).starts_with("applied\n"), "Static frame was not applied");
    }
}

static void randomFrames(const SFiles& files) {
    const auto config = "{\"DP-1\":" + files.entry(R"(,"progress":"random","frame":1)") + '}';
    files.write(config);
    std::size_t                draw = 0;
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); },
                                      [&](std::size_t count) {
                                          require(count == 2, "Wrong number of frames offered for random selection");
                                          return draw++;
                                      }};
    for (std::size_t frame : {0U, 1U}) {
        const auto status = queue(loader, "hyprheic reload DP-1");
        waitReady(loader);
        const auto error = loader.dispatchReady([frame](const auto&, const auto& image) -> SWallpaperApplyResult {
            expectFrame(image, frame);
            return {};
        });
        require(!error && loader.command(status, {}).starts_with("applied\n"), "Random frame was not applied");
        require(Hyprheic::readSelections(files.settings()).at("DP-1").frame == 1, "Random load changed the saved frame");
    }
}

static void sequentialFrames(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry(R"(,"progress":"sequential")") + ",\"DP-2\":" + files.entry() + '}');
    std::size_t shown = 0;
    const auto  load  = [&](auto& loader, std::size_t frame) {
        const auto status = queue(loader, "hyprheic reload DP-1");
        waitReady(loader);
        auto error = loader.dispatchReady([&](const auto&, const auto& image) -> SWallpaperApplyResult {
            expectFrame(image, frame);
            ++shown;
            return {};
        });
        require(!error, "Sequential frame failed to apply");
        if (loader.command(status, {}) == "pending") {
            waitReady(loader);
            error = loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("Frame applied twice"); });
        }
        require(!error && loader.command(status, {}).starts_with("applied\n"), "Sequential load did not complete");
        const auto settings = Hyprheic::readSelections(files.settings());
        require(settings.at("DP-1").frame == 1 - frame, "Sequential load did not save the next frame");
        require(settings.at("DP-2").frame == 1, "Sequential load changed another output");
    };
    {
        Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }, {}, {}, [] { return std::nullopt; }};
        load(loader, 0);
    }
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    load(loader, 1);
    load(loader, 0);
    require(shown == 3, "Expected three applied frames");
}

static void sequentialRetention(const SFiles& files) {
    const auto config = "{\"DP-1\":" + files.entry(R"(,"progress":"sequential","frame":0)") + '}';
    const auto edited = "{\"DP-1\":" + files.entry(R"(,"progress":"static","frame":0)") + '}';
    files.write(config);
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    const auto                 old = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    const auto latest = queue(loader, "hyprheic reload DP-1");
    const auto stale  = loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("Superseded frame was applied"); });
    require(!stale, "Superseded frame reported a diagnostic");
    require(loader.command(old, {}) == "superseded", "Old request not superseded");
    waitReady(loader);
    loader.dispatchReady([](const auto&, const auto& image) -> SWallpaperApplyResult {
        expectFrame(image, 0);
        return {"test upload failed"};
    });
    require(loader.command(latest, {}).starts_with("failed "), "Upload failure not reported");
    require(Hyprheic::readSelections(files.settings()).at("DP-1").frame == 0, "Failed or superseded load advanced frame");

    const auto changed = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    files.write(edited);
    loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { return {}; });
    if (loader.command(changed, {}) == "pending") {
        waitReady(loader);
        loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("Frame applied twice"); });
    }
    const auto setting = Hyprheic::readSelections(files.settings()).at("DP-1");
    require(setting.frame == 0 && setting.progress == Hyprheic::eWallpaperProgress::STATIC, "A sequential load overwrote an edited selection");
}

static void appearanceSeed(const SFiles& files) {
    std::optional<bool>        dark    = false;
    unsigned int               queries = 0;
    const auto                 config  = "{\"DP-1\":" + files.entry(R"(,"progress":"sequential")") + '}';
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); },
                                      {},
                                      {},
                                      [&] {
                                          ++queries;
                                          return dark;
                                      }};
    const auto                 dispatch = [&](bool white, std::size_t next, bool fail = false) {
        waitReady(loader);
        return loader.dispatchReady([&](const auto&, const auto& image) -> SWallpaperApplyResult {
            require(image && !image->rgba.empty() && image->rgba.front() == (white ? 255 : 0), "Wrong appearance seed pixels");
            require(image->followingFrame == next, "Wrong next public cursor");
            return fail ? SWallpaperApplyResult{"test upload failure"} : SWallpaperApplyResult{};
        });
    };
    const auto savedCursor = [&](std::size_t next) {
        waitReady(loader);
        require(!loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("Frame applied twice"); }), "Cursor save failed");
        const auto entry = Hyprheic::readSelections(files.settings()).at("DP-1");
        require(entry.hasFrame && entry.frame == next, "Adoption did not persist the next public cursor");
    };
    files.write(config);
    loader.restore({"DP-1"});
    waitReady(loader);
    require(!Hyprheic::readSelections(files.settings()).at("DP-1").hasFrame, "Decode persisted a cursor before adoption");
    require(!dispatch(true, 0), "Light startup seed failed");
    savedCursor(0);
    dark = true;
    queue(loader, "hyprheic reload DP-1");
    require(!dispatch(false, 1), "Wrapped zero was reseeded");
    savedCursor(1);
    require(queries == 1, "A saved cursor queried the desktop");

    files.write(config);
    loader.restore({"DP-1"});
    require(!dispatch(false, 1), "Dark startup seed failed");
    savedCursor(1);
    dark = false;
    files.write(config);
    queue(loader, "hyprheic reload DP-1");
    require(!dispatch(true, 0), "Light reload seed failed");
    savedCursor(0);

    dark = true;
    files.write(config);
    const auto stale = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    const auto latest = queue(loader, "hyprheic reload DP-1");
    require(!loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("Superseded seed was applied"); }),
            "Superseded seed reported an error");
    require(loader.command(stale, {}) == "superseded", "Seed was not superseded");
    require(dispatch(false, 1, true).has_value() && loader.command(latest, {}).starts_with("failed "), "Failed seed did not report failure");
    require(!Hyprheic::readSelections(files.settings()).at("DP-1").hasFrame, "Failed or superseded seed wrote a cursor");

    dark = std::nullopt;
    queue(loader, "hyprheic reload DP-1");
    require(!dispatch(false, 1), "Unavailable preference did not fall back to frame zero");
    savedCursor(1);
    dark = false;
    for (const auto fields : {R"(,"progress":"sequential","frame":0)", R"(,"progress":"sequential","frame":null)"}) {
        files.write("{\"DP-1\":" + files.entry(fields) + '}');
        queue(loader, "hyprheic reload DP-1");
        require(!dispatch(false, 1), "A present cursor was reseeded");
        savedCursor(1);
    }
    require(queries == 6, "Only unseeded sequential loads should query appearance");
}

static void exactPathAfterPublication(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + ",\"--\":" + files.entry() + "}");
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    for (const auto invalid : {std::string_view{}, std::string_view{"DP/1"}, std::string_view{"DP 1"}, std::string_view{"DP\t1"}, std::string_view{"DP\0X", 4}}) {
        require(loader.command("hyprheic reload " + std::string{invalid}, {std::string{invalid}}) == "failed expected a single output name",
                "an invalid name must not queue a request even if connected");
    }
    for (const std::string target : {"DP-1", "--"}) {
        const auto status = queue(loader, "hyprheic reload " + target, {"DP-1", "--"});
        waitReady(loader);
        require(loader.command(status, {}) == "pending", "decoded pixels settled status before publication");
        bool applied = false;
        loader.dispatchReady([&](const auto& output, const auto& image) -> SWallpaperApplyResult {
            require(loader.command(status, {}) == "pending", "status settled before the compositor callback finished");
            require(output == target && image && image->setting.scale == Hyprheic::eWallpaperScale::LETTERBOX, "wrong output or scale");
            require(image->setting.frame == 1 && image->width == 64 && image->height == 64 && image->rgba.size() == 64 * image->stride, "worker did not decode the secondary item");
            applied = true;
            return {};
        });
        require(applied && loader.command(status, {}) == "applied\n" + target + '\n' + files.wallpaper().string(), "applied output or path was missing or changed");
    }
}

static void rejectStatusFromPreviousLoader(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + "}");
    const auto  apply = [](const auto&, const auto&) -> SWallpaperApplyResult { return {}; };
    std::string stale;
    {
        Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
        stale = queue(loader, "hyprheic reload DP-1");
        waitReady(loader);
        loader.dispatchReady(apply);
    }

    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    const auto                 current = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    loader.dispatchReady(apply);
    require(loader.command(current, {}).starts_with("applied\n"), "replacement loader did not apply the same wallpaper");
    require(current.substr(current.find(':')) == stale.substr(stale.find(':')), "test requests must share their sequence number");
    require(loader.command(stale, {}) == "unknown", "a stale request ID was accepted by a replacement loader");
    const auto prefix = current.substr(0, current.find(':') + 1);
    for (const auto* invalid : {"", "0", "01", "+1", "-1", "1 ", "1\n", "1:1", "18446744073709551616"})
        require(loader.command(prefix + invalid, {}) == "unknown", "malformed status token was accepted: " + prefix + invalid);
    require(loader.command("hyprheic status 1", {}) == "unknown", "a bare sequence number was accepted");
}

static void restoreConnectedOutputs(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + ",\"DP-2\":" + files.entry() + ",\"disconnected\":" + files.entry() + "}");
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    loader.restore({"DP-1", "DP-2", "DP-3"});
    std::vector<std::string> displayed;
    for (int i = 0; i < 3; ++i) {
        waitReady(loader);
        loader.dispatchReady([&](const auto& output, const auto& image) -> SWallpaperApplyResult {
            if (image)
                displayed.push_back(output);
            return {};
        });
    }
    require(displayed == std::vector<std::string>{"DP-1", "DP-2"}, "startup did not restore exactly the connected outputs with a selection");
}

static void reloadFailuresRetain(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + "}");
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    std::string                displayed;
    std::uint64_t              lastConfigToast = 0;
    const auto                 apply           = [&](const auto&, const auto& image) -> SWallpaperApplyResult {
        if (!displayed.empty())
            return {"simulated GPU upload failure"};
        displayed = image ? image->setting.path : "normal background";
        return {};
    };
    const auto initial = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    require(!loader.dispatchReady(apply) && loader.command(initial, {}).starts_with("applied\n"), "could not show initial selection");

    const auto failedUpload = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    const auto upload = loader.dispatchReady(apply);
    require(upload && upload->kind == eWallpaperDiagnostic::APPLY && upload->output == "DP-1", "Upload failure was not classified");
    require(upload && Hyprheic::wallpaperFailureToast(*upload, lastConfigToast) == "hyprheic: DP-1: Could not render wallpaper. Background unchanged.",
            "Wrong upload failure toast");
    require(loader.command(failedUpload, {}) == "failed simulated GPU upload failure", "upload diagnostic was lost");

    files.write(R"({"DP-1":{"path":"/missing-hyprheic.heic","scale":"zoom"}})");
    const auto failOnPublish = [](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("invalid selection was published"); };
    const auto failedDecode  = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    const auto missing = loader.dispatchReady(failOnPublish);
    require(missing && missing->kind == eWallpaperDiagnostic::LOAD && missing->output == "DP-1", "Missing wallpaper failure was not classified");
    require(loader.command(failedDecode, {}).starts_with("failed DP-1: Open HEIC:"), "read failure diagnostic was lost");

    const auto badImage = files.directory / "broken.heic";
    std::ofstream{badImage} << "not a HEIC";
    files.write(R"({"DP-1":")" + badImage.string() + R"("})");
    const auto unreadableFrame = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    const auto broken = loader.dispatchReady(failOnPublish);
    require(broken && broken->kind == eWallpaperDiagnostic::LOAD && broken->output == "DP-1" && broken->detail.contains("Read HEIC"), "Decode failure was not classified");
    require(broken && Hyprheic::wallpaperFailureToast(*broken, lastConfigToast) == "hyprheic: DP-1: Could not read or decode wallpaper. Background unchanged.",
            "Wrong decode failure toast");
    require(loader.command(unreadableFrame, {}).starts_with("failed DP-1: Read HEIC"), "Decode failure status was lost");

    files.write("{");
    const auto failedConfig = queue(loader, "hyprheic reload");
    for (int i = 0; i < 2; ++i) {
        waitReady(loader);
        const auto diagnostic = loader.dispatchReady(failOnPublish);
        require(diagnostic && diagnostic->kind == eWallpaperDiagnostic::CONFIG && diagnostic->output.empty(), "Shared config failure was not classified");
    }
    require(loader.command(failedConfig, {}).starts_with("failed ") && displayed == files.wallpaper().string(), "invalid all-output config removed wallpaper");
}

static void saveFailureAfterApply(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry(R"(,"progress":"sequential","frame":0)") + '}');
    require(std::filesystem::create_directory(files.settings().string() + ".lock"), "could not set up config write failure");
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    const auto                 request = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    const auto applied = loader.dispatchReady([](const auto&, const auto& image) -> SWallpaperApplyResult {
        expectFrame(image, 0);
        return {};
    });
    require(!applied, "Unexpected diagnostic before saving");
    waitReady(loader);
    const auto saved = loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("Frame applied twice"); });
    require(saved && saved->kind == eWallpaperDiagnostic::SAVE && saved->output == "DP-1" && saved->detail.contains("could not save the next frame"),
            "Cursor save failure was not classified");
    std::uint64_t lastConfigToast = 0;
    require(saved && Hyprheic::wallpaperFailureToast(*saved, lastConfigToast) == "hyprheic: DP-1: Wallpaper applied, but could not save the next frame.",
            "Wrong cursor save warning");
    require(loader.command(request, {}) == "applied\nDP-1\n" + files.wallpaper().string(), "Cursor save failure changed application status");
    require(Hyprheic::readSelections(files.settings()).at("DP-1").frame == 0, "Failed save advanced cursor");
}

static void disconnectDiagnostic(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + '}');
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    const auto                 request = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    const auto disconnected = loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { return {"output is no longer available: DP-1", true}; });
    require(disconnected && disconnected->kind == eWallpaperDiagnostic::DISCONNECTED, "Output loss was classified as an actionable apply failure");
    std::uint64_t lastConfigToast = 0;
    require(disconnected && !Hyprheic::wallpaperFailureToast(*disconnected, lastConfigToast), "Normal output loss requested a toast");
    require(loader.command(request, {}) == "failed output is no longer available: DP-1", "Output loss status was changed");

    const auto removed = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    loader.removeOutput("DP-1");
    require(!loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("Disconnected frame was applied"); }),
            "Discarded output reported a diagnostic");
    require(loader.command(removed, {}) == "failed output disconnected before application", "Disconnected output status was changed");
}

static void runtimeToasts(const SFiles& files) {
    files.write("{");
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    std::uint64_t              lastConfigToast = 0;
    const auto                 apply           = [](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("Malformed config was applied"); };

    for (int reload = 0; reload < 2; ++reload) {
        const auto request = queue(loader, "hyprheic reload");
        waitReady(loader);
        const auto first = loader.dispatchReady(apply);
        require(first && Hyprheic::wallpaperFailureToast(*first, lastConfigToast) == "hyprheic: Could not read selection.json. Backgrounds unchanged.",
                "Shared config toast missing or incorrect");
        waitReady(loader);
        const auto second = loader.dispatchReady(apply);
        require(second && !Hyprheic::wallpaperFailureToast(*second, lastConfigToast), "Duplicate shared config toast");
        require(loader.command(request, {}).starts_with("failed "), "Config failure status was lost");
    }

    const auto stale = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    files.write("{\"DP-1\":" + files.entry() + '}');
    const auto current = queue(loader, "hyprheic reload DP-1");
    require(!loader.dispatchReady(apply) && loader.command(stale, {}) == "superseded", "Superseded config failure could request a toast");
    waitReady(loader);
    const auto success = loader.dispatchReady([](const auto&, const auto& image) -> SWallpaperApplyResult {
        expectFrame(image, 1);
        return {};
    });
    require(!success && loader.command(current, {}).starts_with("applied\n"), "Successful reload produced a diagnostic");

    const auto missing = queue(loader, "hyprheic reload DP-2");
    waitReady(loader);
    const auto unconfigured = loader.dispatchReady(apply);
    require(unconfigured && !Hyprheic::wallpaperFailureToast(*unconfigured, lastConfigToast), "Unconfigured output requested a toast");
    require(loader.command(missing, {}) == "failed no saved wallpaper for DP-2", "Unconfigured output status was changed");
}

static void supersedeAndRemove(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + ",\"DP-2\":" + files.entry() + "}");
    Hyprheic::CWallpaperLoader         loader{[&] { return files.settings(); }};
    std::map<std::string, std::string> displayed;
    const auto                         apply = [&](const auto& output, const auto& image) -> SWallpaperApplyResult {
        if (image)
            displayed[output] = image->setting.path;
        else
            displayed.erase(output);
        return {};
    };
    const auto drain = [&] {
        waitReady(loader);
        loader.dispatchReady(apply);
    };
    const auto older = queue(loader, "hyprheic reload");
    waitReady(loader); // DP-1 is decoded but has not been published; DP-2 shares this config snapshot.
    const auto newer = queue(loader, "hyprheic reload DP-1");
    require(loader.command(older, {}) == "superseded", "overlapping older request was not superseded");
    drain();
    require(displayed.empty(), "a ready stale image was published");
    drain();
    require(displayed.size() == 1 && displayed.contains("DP-2"), "non-overlapping output was dropped with the stale result");
    drain();
    require(displayed.size() == 2 && loader.command(newer, {}).starts_with("applied\n"), "latest per-output image was not published");

    files.write("{\"DP-1\":" + files.entry() + "}");
    const auto remove = queue(loader, "hyprheic reload");
    drain();
    require(loader.command(remove, {}) == "pending", "all-output status settled before the last output");
    drain();
    require(displayed.size() == 1 && displayed.contains("DP-1") && loader.command(remove, {}) == "applied", "valid all-output reload did not remove the missing output");
}

static void pendingUnloadAndBoundedStatus(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + "}");
    int fd = -1;
    {
        Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
        fd               = loader.fd();
        const auto first = queue(loader, "hyprheic reload DP-1");
        waitReady(loader);
        std::string latest;
        for (int i = 0; i < 300; ++i)
            latest = queue(loader, "hyprheic reload DP-1");
        require(loader.command(first, {}) == "unknown", "obsolete request IDs were retained indefinitely");
        require(loader.command(latest, {}) == "pending", "latest request should be pending at unload");
        require(loader.command("hyprheic status 1x", {}) == "unknown" && loader.command("hyprheic status 0", {}) == "unknown", "malformed status ID accepted");
    }
    require(fcntl(fd, F_GETFD) == -1 && errno == EBADF, "unload leaked the worker descriptor");
    require(std::filesystem::exists(files.settings()), "unload removed the saved settings");
}

static void deferredReplacements(const SFiles& files) {
    constexpr auto SEQUENTIAL = R"(,"progress":"sequential","frame":0,"fade":1000)";
    files.write("{\"DP-1\":" + files.entry(SEQUENTIAL) + ",\"DP-2\":" + files.entry() + '}');
    const auto cursor = [&] { return Hyprheic::readSelections(files.settings()).at("DP-1").frame; };
    const auto defer  = [](const auto& output, const auto& image) -> SWallpaperApplyResult {
        require(output == "DP-1" && image.has_value(), "unexpected fade candidate");
        return {.error = {}, .deferred = true};
    };
    const auto notApplied = [](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("stale image was adopted"); };
    {
        Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
        const auto                 stage = [&] {
            const auto request = queue(loader, "hyprheic reload DP-1");
            waitReady(loader);
            require(!loader.dispatchReady(defer) && loader.command(request, {}) == "pending", "staged wallpaper was not pending");
            return request;
        };
        const auto first = stage();
        const auto other = queue(loader, "hyprheic reload DP-2");
        waitReady(loader);
        require(!loader.dispatchReady([](const auto& output, const auto& image) -> SWallpaperApplyResult {
            require(output == "DP-2" && image.has_value(), "pending fade blocked the other output");
            return {};
        }) && loader.command(other, {}).starts_with("applied\n"),
                "other output did not apply");
        require(cursor() == 0, "deferred wallpaper advanced the cursor");

        const auto newest = stage();
        require(loader.command(first, {}) == "superseded", "newest result did not supersede the staged wallpaper");
        const auto adopted = loader.resume("DP-1", [](const auto& output, const auto& image) -> SWallpaperApplyResult {
            require(output == "DP-1", "resumed the wrong output");
            expectFrame(image, 0);
            return {};
        });
        require(!adopted, "resuming staged wallpaper failed");
        const auto next = queue(loader, "hyprheic reload DP-1");
        waitReady(loader);
        require(!loader.dispatchReady(notApplied) && loader.command(newest, {}).starts_with("applied\n"), "adopted wallpaper did not complete after saving");
        require(cursor() == 1, "adopted wallpaper did not save the next index");
        waitReady(loader);
        require(!loader.dispatchReady([](const auto&, const auto& image) -> SWallpaperApplyResult {
            expectFrame(image, 1);
            return {.error = {}, .deferred = true};
        }) && loader.command(next, {}) == "pending",
                "queued reload did not read the advanced cursor");

        files.write("{");
        const auto broken = queue(loader, "hyprheic reload DP-1");
        waitReady(loader);
        require(loader.dispatchReady(notApplied).has_value() && loader.command(broken, {}).starts_with("failed"), "broken replacement was not reported");
        require(!loader.resume("DP-1", notApplied), "failed replacement left stale work");

        files.write("{\"DP-1\":" + files.entry(SEQUENTIAL) + '}');
        const auto beforeRemoval = stage();
        files.write("{}");
        const auto removal = queue(loader, "hyprheic reload", {"DP-1"});
        waitReady(loader);
        require(!loader.dispatchReady([](const auto&, const auto& image) -> SWallpaperApplyResult {
            require(!image, "removal did not discard the staged image");
            return {};
        }) && loader.command(removal, {}) == "applied" &&
                    loader.command(beforeRemoval, {}) == "superseded",
                "removal did not replace staged work");
        require(!loader.resume("DP-1", notApplied), "removed output retained staged work");

        files.write("{\"DP-1\":" + files.entry(SEQUENTIAL) + '}');
        const auto disconnected = stage();
        loader.removeOutput("DP-1");
        require(loader.command(disconnected, {}).starts_with("failed") && !loader.resume("DP-1", notApplied), "disconnect left a staged image");
        stage();
    }
    require(cursor() == 0, "unload saved an unapplied staged image");
}

static void timeFrames(const SFiles& files) {
    using namespace std::chrono_literals;
    const auto config = "{\"DP-1\":" + files.entry(R"(,"progress":"time","frame":1)") + '}';
    files.write(config);
    std::atomic<std::chrono::seconds> time{2h};
    Hyprheic::CWallpaperLoader        loader{[&] { return files.settings(); }, {}, [&] { return time.load(); }};
    const auto                        observe = [&](std::size_t frame) {
        waitReady(loader);
        const auto diagnostic = loader.dispatchReady([frame](const auto&, const auto& image) -> SWallpaperApplyResult {
            expectFrame(image, frame);
            require(!image->followingFrame, "time mode tried to save a cursor");
            return {};
        });
        if (diagnostic)
            throw std::runtime_error(diagnostic->detail);
        std::ifstream     input{files.settings()};
        const std::string bytes{std::istreambuf_iterator<char>{input}, {}};
        require(bytes == config, "time mode changed the saved config");
    };
    loader.restore({"DP-1"});
    observe(1); // Previous day's 22:00 still, the black primary.
    for (const auto [clock, frame] : {std::pair{6h + 29min + 59s, 1U}, std::pair{6h + 30min + 0s, 0U}, std::pair{22h + 0s, 1U}}) {
        time.store(clock);
        const auto request = queue(loader, "hyprheic reload DP-1");
        observe(frame);
        require(loader.command(request, {}).starts_with("applied\n"), "time-mode reload did not apply");
    }

    for (const auto* name : {"plain.heic", "h24-invalid.heic", "h24-reordered.heic"}) {
        const auto bad           = files.directory / name;
        const auto invalidConfig = R"({"DP-1":{"path":")" + bad.string() + R"(","progress":"time"}})";
        files.write(invalidConfig);
        const auto request = queue(loader, "hyprheic reload DP-1");
        waitReady(loader);
        const auto error = loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("bad schedule published"); });
        require(error && error->kind == eWallpaperDiagnostic::LOAD && error->detail.contains("h24 schedule"), "missing schedule load failure");
        if (std::string_view{name} == "h24-reordered.heic")
            require(error && error->detail.contains("ambiguous top-level image order"), "time mode did not reject ambiguous item order");
        require(loader.command(request, {}).starts_with("failed "), "bad schedule did not fail request");
        std::ifstream input{files.settings()};
        require(std::string{std::istreambuf_iterator<char>{input}, {}} == invalidConfig, "failed schedule changed the saved config");
    }
}

static void scheduledRefresh(const SFiles& files) {
    using namespace std::chrono_literals;
    const auto config = R"({"DP-1":)" + files.entry(R"(,"progress":"time","frame":1)") + R"(,"DP-2":)" + files.entry(R"(,"progress":"sequential","frame":0)") + R"(,"DP-3":)" +
        files.entry(R"(,"progress":"random")") + R"(,"DP-4":)" + files.entry() + '}';
    files.write(config);
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }, {}, [] { return 6h + 30min; }};
    const auto                 request = queue(loader, "hyprheic refresh", {"DP-1", "DP-2", "DP-3", "DP-4", "DP-5"});
    int                        applied = 0;
    while (loader.command(request, {}) == "pending") {
        waitReady(loader);
        const auto error = loader.dispatchReady([&](const auto& output, const auto& image) -> SWallpaperApplyResult {
            require(output == "DP-1", "refresh touched an output without a time selection");
            expectFrame(image, 0);
            ++applied;
            return {};
        });
        require(!error, "scheduled refresh reported a failure");
    }
    require(applied == 1 && loader.command(request, {}) == "refreshed", "the time output did not refresh");
    std::ifstream input{files.settings()};
    require(std::string{std::istreambuf_iterator<char>{input}, {}} == config, "scheduled refresh changed saved settings");
}

static void refreshOutputs(const SFiles& files) {
    using namespace std::chrono_literals;
    const auto entry  = [&](std::string_view name) { return R"({"path":")" + (files.directory / name).string() + R"(","progress":"time"})"; };
    const auto config = R"({"DP-1":)" + files.entry(R"(,"progress":"time")") + R"(,"DP-2":)" + entry("h24-later.heic") + R"(,"DP-3":)" + entry("h24-invalid.heic") + R"(,"DP-4":)" +
        files.entry(R"(,"progress":"time")") + '}';
    files.write(config);
    std::atomic<int>           samples = 0;
    std::atomic<int>           reads   = 0;
    Hyprheic::CWallpaperLoader loader{[&] {
                                          ++reads;
                                          return files.settings();
                                      },
                                      {},
                                      [&] { return samples++ == 0 ? 7h : 9h; }};
    const auto                 request = queue(loader, "hyprheic refresh", {"DP-1", "DP-2", "DP-3"});
    std::set<std::string>      applied;
    bool                       failed = false;
    while (loader.command(request, {}) == "pending") {
        waitReady(loader);
        const auto error = loader.dispatchReady([&](const auto& output, const auto& image) -> SWallpaperApplyResult {
            require((output == "DP-1" || output == "DP-2") && applied.insert(output).second, "unexpected refresh output");
            expectFrame(image, output == "DP-1" ? 0 : 1);
            return {};
        });
        if (error) {
            require(!failed && error->output == "DP-3" && error->kind == eWallpaperDiagnostic::LOAD, "wrong refresh diagnostic");
            failed = true;
        }
    }
    require(applied.size() == 2 && failed && loader.command(request, {}).starts_with("failed "), "one invalid schedule blocked other outputs or was hidden");
    require(samples == 1 && reads == 1, "outputs in one refresh did not share a settings and clock snapshot");
}

static void refreshPriority(const SFiles& files) {
    using namespace std::chrono_literals;
    files.write(R"({"DP-1":)" + files.entry(R"(,"progress":"time")") + '}');
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }, {}, [] { return 7h; }};
    const auto                 manual = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    const auto skipped = queue(loader, "hyprheic refresh", {"DP-1"});
    require(loader.command(skipped, {}) == "refreshed" && loader.command(manual, {}) == "pending", "refresh superseded a manual load");
    const auto apply = [](const auto&, const auto& image) -> SWallpaperApplyResult {
        expectFrame(image, 0);
        return {};
    };
    require(!loader.dispatchReady(apply) && loader.command(manual, {}).starts_with("applied\n"), "manual load did not retain priority");

    const auto stale = queue(loader, "hyprheic refresh", {"DP-1"});
    waitReady(loader);
    loader.removeOutput("DP-1");
    loader.restore({"DP-1"});
    require(!loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("detached refresh applied"); }),
            "a detached refresh reported an error");
    require(loader.command(stale, {}) == "refreshed", "detached refresh did not settle");
    waitReady(loader);
    require(!loader.dispatchReady(apply), "the reconnected output could not restore");
}

static void reloadOvertakesRefresh(const SFiles& files, bool defer) {
    using namespace std::chrono_literals;
    const auto  entry = files.entry(R"(,"progress":"time","fade":5000)");
    std::string config{R"({"DP-1":)"};
    config.append(entry).append(R"(,"DP-2":)").append(entry).push_back('}');
    files.write(config);
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }, {}, [] { return 7h; }};
    const auto                 refresh = queue(loader, "hyprheic refresh");
    waitReady(loader);

    if (defer) {
        bool called = false;
        require(!loader.dispatchReady([&](const auto& output, const auto& image) -> SWallpaperApplyResult {
            require(output == "DP-1", "expected to defer the first refresh output");
            expectFrame(image, 0);
            called = true;
            return {.error = {}, .deferred = true};
        }) && called,
                "refresh did not reach the deferred state");
    }

    const auto reload = queue(loader, "hyprheic reload DP-1");
    const auto stale  = [](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("superseded refresh result reached apply"); };
    if (defer)
        require(!loader.resume("DP-1", stale), "discarding a deferred refresh reported a failure");
    else
        require(!loader.dispatchReady(stale), "discarding a ready refresh reported a failure");
    require(loader.command(refresh, {}) == "pending" && loader.command("hyprheic refresh", {"DP-2"}) == "busy", "the superseded refresh settled before its other output");

    const auto dispatch = [&](std::string_view target) {
        waitReady(loader);
        bool called = false;
        require(!loader.dispatchReady([&](const auto& output, const auto& image) -> SWallpaperApplyResult {
            require(output == target, "publication reached the wrong output");
            expectFrame(image, 0);
            called = true;
            return {};
        }) && called,
                "expected wallpaper did not reach apply");
    };
    dispatch("DP-2");
    require(loader.command(refresh, {}) == "superseded" && loader.command(reload, {}) == "pending", "the sibling refresh or manual reload settled out of order");
    dispatch("DP-1");
    require(loader.command(reload, {}) == "applied\nDP-1\n" + files.wallpaper().string(), "explicit reload did not apply after superseding refresh");
}

static void rejectOverlappingRefresh(const SFiles& files) {
    using namespace std::chrono_literals;
    const auto  entry = files.entry(R"(,"progress":"time","fade":5000)");
    std::string config{R"({"DP-1":)"};
    config.append(entry).append(R"(,"DP-2":)").append(entry).push_back('}');
    files.write(config);
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }, {}, [] { return 7h; }};
    const auto                 request = queue(loader, "hyprheic refresh");
    waitReady(loader);
    require(loader.command("hyprheic refresh", {"DP-1", "DP-2"}) == "busy", "overlapping refresh was not rejected");

    for (int i = 0; i < 2; ++i) {
        waitReady(loader);
        require(!loader.dispatchReady([](const auto& output, const auto& image) -> SWallpaperApplyResult {
            expectFrame(image, 0);
            return {.error = {}, .deferred = output == "DP-1"};
        }),
                "failed to dispatch a scheduled result");
    }
    require(loader.command(request, {}) == "pending" && loader.command("hyprheic refresh", {"DP-2"}) == "busy", "refresh was no longer outstanding while a result was deferred");

    const auto adopted = loader.resume("DP-1", [](const auto&, const auto& image) -> SWallpaperApplyResult {
        expectFrame(image, 0);
        return {};
    });
    require(!adopted && loader.command(request, {}) == "refreshed", "refresh did not complete after the deferred output was adopted");
    const auto next = queue(loader, "hyprheic refresh", {"DP-1"});
    waitReady(loader);
    const auto error = loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("unchanged still applied"); });
    require(!error && loader.command(next, {}) == "refreshed", "next refresh did not complete");
}

static void timeZoneChange(const SFiles& files) {
    const auto now = std::time(nullptr);
    std::tm    utc{};
    require(gmtime_r(&now, &utc) != nullptr, "could not read UTC time for the timezone test");
    files.write(R"({"DP-1":)" + files.entry(R"(,"progress":"time")") + '}');

    // Each load owns its worker. Update the test process's environment only while no worker is alive.
    const auto setZone = [&](int hour) {
        const auto zone = "TST" + std::to_string(utc.tm_hour - hour);
        require(setenv("TZ", zone.c_str(), 1) == 0, "could not set test timezone");
    };
    const auto load = [&](bool startup, std::uint8_t expected) {
        Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
        if (startup)
            loader.restore({"DP-1"});
        else
            static_cast<void>(queue(loader, "hyprheic reload DP-1"));
        waitReady(loader);
        bool       applied = false;
        const auto error   = loader.dispatchReady([&](const auto&, const auto& image) -> SWallpaperApplyResult {
            require(image && !image->rgba.empty(), "scheduled wallpaper did not decode");
            require(image->rgba.front() == expected, "time mode did not use the current process timezone");
            applied = true;
            return {};
        });
        require(!error && applied, "time mode did not publish the scheduled wallpaper");
    };
    setZone(2);
    tzset();
    load(true, 0);
    setZone(12);
    load(false, 255);
}

static void unchangedRefresh(const SFiles& files) {
    using namespace std::chrono_literals;
    const auto config = R"({"DP-1":)" + files.entry(R"(,"progress":"time","fade":5000)") + '}';
    files.write(config);
    std::atomic<std::chrono::seconds> clock{7h};
    Hyprheic::CWallpaperLoader        loader{[&] { return files.settings(); }, {}, [&] { return clock.load(); }};
    const auto                        check = [&](std::string_view command, std::optional<std::size_t> expected) {
        const auto request = queue(loader, command, {"DP-1"});
        bool       applied = false;
        while (loader.command(request, {}) == "pending") {
            waitReady(loader);
            const auto diagnostic = loader.dispatchReady([&](const auto&, const auto& image) -> SWallpaperApplyResult {
                require(expected.has_value(), "unchanged scheduled still reached the apply callback");
                expectFrame(image, *expected);
                applied = true;
                return {};
            });
            require(!diagnostic, "a refresh unexpectedly failed");
        }
        require(applied == expected.has_value(), "replacement was not applied");
        const auto reply = loader.command(request, {});
        require(reply == "refreshed" || reply.starts_with("applied\n"), "wallpaper request did not complete");
    };
    check("hyprheic refresh", 0);
    check("hyprheic refresh", {});
    clock.store(22h);
    check("hyprheic refresh", 1);
    check("hyprheic refresh", {});
    check("hyprheic reload DP-1", 1);
    const auto alias = files.directory / "alias.heic";
    std::filesystem::create_symlink(files.wallpaper(), alias);
    const auto aliasConfig = R"({"DP-1":{"path":")" + alias.string() + R"(","scale":"letterbox","progress":"time","fade":5000}})";
    files.write(aliasConfig);
    check("hyprheic refresh", {});
    auto zoom = aliasConfig;
    zoom.replace(zoom.find("letterbox"), std::string_view{"letterbox"}.size(), "zoom");
    files.write(zoom);
    check("hyprheic refresh", 1);
    auto replacement = files.directory / "replacement.heic";
    std::filesystem::copy_file(files.directory / "h24-later.heic", replacement);
    std::filesystem::rename(replacement, files.wallpaper());
    check("hyprheic refresh", 1);
    check("hyprheic refresh", {});
}

static void rejectFifo(const SFiles& files) {
    std::filesystem::remove(files.wallpaper());
    require(mkfifo(files.wallpaper().c_str(), 0600) == 0, "could not set up FIFO");
    files.write("{\"DP-1\":" + files.entry() + "}");
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    const auto                 request = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    loader.dispatchReady([](const auto&, const auto&) -> SWallpaperApplyResult { throw std::runtime_error("FIFO was published"); });
    require(loader.command(request, {}).contains("expected a regular file"), "non-regular input was not rejected");
}

int main(int argc, char** argv) try {
    require(argc == 3, "expected mode and HEIC fixture path");
    const SFiles           files{argv[2]};
    const std::string_view mode{argv[1]};
    if (mode == "publication")
        exactPathAfterPublication(files);
    else if (mode == "request-identity")
        rejectStatusFromPreviousLoader(files);
    else if (mode == "startup")
        restoreConnectedOutputs(files);
    else if (mode == "static")
        staticFrames(files);
    else if (mode == "random")
        randomFrames(files);
    else if (mode == "time") {
        for (const auto* name : {"plain.heic", "h24-invalid.heic", "h24-reordered.heic"})
            std::filesystem::copy_file(std::filesystem::path{argv[2]}.parent_path() / name, files.directory / name);
        timeFrames(files);
    } else if (mode == "refresh") {
        scheduledRefresh(files);
        for (const auto* name : {"h24-later.heic", "h24-invalid.heic"})
            std::filesystem::copy_file(std::filesystem::path{argv[2]}.parent_path() / name, files.directory / name);
        refreshOutputs(files);
        refreshPriority(files);
        rejectOverlappingRefresh(files);
        unchangedRefresh(files);
    } else if (mode == "refresh-supersession") {
        reloadOvertakesRefresh(files, false);
        reloadOvertakesRefresh(files, true);
    } else if (mode == "timezone")
        timeZoneChange(files);
    else if (mode == "sequential")
        sequentialFrames(files);
    else if (mode == "sequential-retention")
        sequentialRetention(files);
    else if (mode == "appearance")
        appearanceSeed(files);
    else if (mode == "failure")
        reloadFailuresRetain(files);
    else if (mode == "save-failure")
        saveFailureAfterApply(files);
    else if (mode == "disconnect")
        disconnectDiagnostic(files);
    else if (mode == "runtime-toasts")
        runtimeToasts(files);
    else if (mode == "supersession")
        supersedeAndRemove(files);
    else if (mode == "unload")
        pendingUnloadAndBoundedStatus(files);
    else if (mode == "deferred")
        deferredReplacements(files);
    else if (mode == "fifo")
        rejectFifo(files);
    else
        throw std::runtime_error("unknown test mode");
    return 0;

} catch (const std::exception& error) {
    std::fputs(error.what(), stderr);
    std::fputc('\n', stderr);
    return 1;
}
