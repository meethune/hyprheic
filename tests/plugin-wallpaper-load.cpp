#include <cstdio>
#include <exception>
#include <filesystem>
#include <print>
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

    std::string entry() const {
        return "{\"path\":\"" + (directory / " wallpaper.heic ").string() + "\\n\",\"scale\":\"letterbox\",\"frame\":1}";
    }
};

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
    require(poll(&fd, 1, 3000) == 1 && (fd.revents & POLLIN), "worker did not signal readiness");
}

static void exactPathAfterPublication(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + ",\"--\":" + files.entry() + "}");
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    for (const std::string target : {"DP-1", "--"}) {
        const auto status = queue(loader, "hyprheic reload " + target, {"DP-1", "--"});
        waitReady(loader);
        require(loader.command(status, {}) == "pending", "decoded pixels settled status before publication");
        bool applied = false;
        loader.dispatchReady([&](const auto& output, const auto& image) -> std::string {
            require(loader.command(status, {}) == "pending", "status settled before the compositor callback finished");
            require(output == target && image && image->setting.scale == Hyprheic::EWallpaperScale::LETTERBOX, "wrong output or scale");
            require(image->setting.frame == 1 && image->width == 64 && image->height == 64 && image->rgba.size() == 64 * image->stride, "worker did not decode the secondary item");
            applied = true;
            return {};
        });
        require(applied && loader.command(status, {}) == "applied\n" + target + '\n' + files.wallpaper().string(), "applied output or path was missing or changed");
    }
}

static void rejectStatusFromPreviousLoader(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + "}");
    const auto  apply = [](const auto&, const auto&) -> std::string { return {}; };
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
        loader.dispatchReady([&](const auto& output, const auto& image) -> std::string {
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
    const auto                 apply = [&](const auto&, const auto& image) -> std::string {
        if (!displayed.empty())
            return "simulated GPU upload failure";
        displayed = image ? image->setting.path : "normal background";
        return {};
    };
    const auto initial = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    loader.dispatchReady(apply);
    require(loader.command(initial, {}).starts_with("applied\n"), "could not show initial selection");

    const auto failedUpload = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    loader.dispatchReady(apply);
    require(loader.command(failedUpload, {}) == "failed simulated GPU upload failure", "upload diagnostic was lost");

    files.write("{\"DP-1\":{\"path\":\"/missing-hyprheic.heic\",\"scale\":\"zoom\"}}");
    const auto failOnPublish = [](const auto&, const auto&) -> std::string { throw std::runtime_error("invalid selection was published"); };
    const auto failedDecode  = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    loader.dispatchReady(failOnPublish);
    require(loader.command(failedDecode, {}).starts_with("failed DP-1: Open HEIC:"), "read failure diagnostic was lost");

    files.write("{\"DP-1\":{\"path\":\"/missing-hyprheic.heic\",\"scale\":\"invalid\"}}");
    const auto failedConfig = queue(loader, "hyprheic reload");
    for (int i = 0; i < 2; ++i) {
        waitReady(loader);
        loader.dispatchReady(failOnPublish);
    }
    require(loader.command(failedConfig, {}).starts_with("failed ") && displayed == files.wallpaper().string(), "invalid all-output config removed wallpaper");
}

static void supersedeAndRemove(const SFiles& files) {
    files.write("{\"DP-1\":" + files.entry() + ",\"DP-2\":" + files.entry() + "}");
    Hyprheic::CWallpaperLoader         loader{[&] { return files.settings(); }};
    std::map<std::string, std::string> displayed;
    const auto                         apply = [&](const auto& output, const auto& image) -> std::string {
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

static void rejectFifo(const SFiles& files) {
    std::filesystem::remove(files.wallpaper());
    require(mkfifo(files.wallpaper().c_str(), 0600) == 0, "could not set up FIFO");
    files.write("{\"DP-1\":" + files.entry() + "}");
    Hyprheic::CWallpaperLoader loader{[&] { return files.settings(); }};
    const auto                 request = queue(loader, "hyprheic reload DP-1");
    waitReady(loader);
    loader.dispatchReady([](const auto&, const auto&) -> std::string { throw std::runtime_error("FIFO was published"); });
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
    else if (mode == "failure")
        reloadFailuresRetain(files);
    else if (mode == "supersession")
        supersedeAndRemove(files);
    else if (mode == "unload")
        pendingUnloadAndBoundedStatus(files);
    else if (mode == "fifo")
        rejectFifo(files);
    else
        throw std::runtime_error("unknown test mode");
    return 0;

} catch (const std::exception& error) {
    std::println(stderr, "{}", error.what());
    return 1;
}
