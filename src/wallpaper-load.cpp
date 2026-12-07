#include "wallpaper-load.hpp"
#include "desktop-appearance.hpp"
#include "heic-decoder.hpp"
#include "wallpaper-ipc.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <ctime>
#include <format>
#include <limits>
#include <memory>
#include <random>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Hyprheic;

std::optional<std::string> Hyprheic::wallpaperFailureToast(const SWallpaperDiagnostic& diagnostic, std::uint64_t& lastConfigToast) {
    switch (diagnostic.kind) {
        case eWallpaperDiagnostic::CONFIG:
            // The worker processes the remaining outputs of a request before starting a newer one.
            if (diagnostic.request == lastConfigToast)
                return {};
            lastConfigToast = diagnostic.request;
            return "hyprheic: Could not read selection.json. Backgrounds unchanged.";
        case eWallpaperDiagnostic::LOAD: return "hyprheic: " + diagnostic.output + ": Could not read or decode wallpaper. Background unchanged.";
        case eWallpaperDiagnostic::APPLY: return "hyprheic: " + diagnostic.output + ": Could not render wallpaper. Background unchanged.";
        case eWallpaperDiagnostic::SAVE: return "hyprheic: " + diagnostic.output + ": Wallpaper applied, but could not save the next frame.";
        case eWallpaperDiagnostic::DISCONNECTED:
        case eWallpaperDiagnostic::UNCONFIGURED: return {};
    }
    return {};
}

static std::size_t randomIndex(std::size_t count) {
    std::random_device source;
    return std::uniform_int_distribution<std::size_t>{0, count - 1}(source);
}

static std::chrono::seconds localTimeOfDay() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    std::tm    local{};
    // localtime_r does not refresh timezone state when it is already initialized.
    tzset();
    if (!localtime_r(&now, &local))
        throw std::runtime_error("Read h24 schedule: local time unavailable");
    return std::chrono::hours{local.tm_hour} + std::chrono::minutes{local.tm_min} + std::chrono::seconds{local.tm_sec};
}

static std::array<std::uint64_t, 7> sourceIdentity(const struct stat& info) {
    return {
        info.st_dev,
        info.st_ino,
        static_cast<std::uint64_t>(info.st_size),
        static_cast<std::uint64_t>(info.st_mtim.tv_sec),
        static_cast<std::uint64_t>(info.st_mtim.tv_nsec),
        static_cast<std::uint64_t>(info.st_ctim.tv_sec),
        static_cast<std::uint64_t>(info.st_ctim.tv_nsec),
    };
}

static std::expected<std::optional<SDecodedWallpaper>, std::string> decodeWallpaper(const SWallpaperSelection& setting, const CWallpaperLoader::TRandomFrame& randomFrame,
                                                                                    const CWallpaperLoader::TLocalTime&      localTime,
                                                                                    const CWallpaperLoader::TDarkPreference& darkPreference,
                                                                                    const std::optional<SWallpaperIdentity>& adopted) {
    // Reopen the verified regular file by descriptor: a stale selection must not block on a FIFO,
    // including when its pathname is replaced between validation and libheif's open.
    const Hyprutils::OS::CFileDescriptor file{open(setting.path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK)};
    if (!file.isValid())
        return std::unexpected("Open HEIC: " + std::error_code(errno, std::generic_category()).message());
    struct stat info{};
    if (fstat(file.get(), &info) != 0 || !S_ISREG(info.st_mode))
        return std::unexpected("Read HEIC: expected a regular file");

    const bool          sequential = setting.progress == eWallpaperProgress::SEQUENTIAL;
    std::optional<bool> dark;
    if (sequential && !setting.hasFrame) {
        if (darkPreference)
            dark = darkPreference();
        else if (const auto appearance = readDesktopAppearance())
            dark = *appearance == eWallpaperAppearance::DARK;
    }
    const auto path        = std::filesystem::path{"/proc/self/fd"} / std::to_string(file.get());
    const auto selectFrame = [&](std::size_t count) {
        if (setting.progress == eWallpaperProgress::RANDOM)
            return randomFrame ? randomFrame(count) : randomIndex(count);
        return setting.frame < count ? setting.frame : 0;
    };
    const auto source = sourceIdentity(info);
    const auto decode = [&] -> std::expected<std::optional<SPackedRgba>, std::string> {
        if (setting.progress == eWallpaperProgress::TIME && adopted && adopted->source == source)
            return refreshHeicWallpaperAtTime(path, localTime(), adopted->item);
        auto image = setting.progress == eWallpaperProgress::TIME ? decodeHeicWallpaperAtTime(path, localTime()) :
            dark                                                  ? decodeHeicWallpaperForAppearance(path, *dark) :
                                                                    decodeHeicWallpaper(path, selectFrame);
        if (!image)
            return std::unexpected(std::move(image.error()));
        return std::move(*image);
    };
    auto decoded = decode();
    if (!decoded)
        return std::unexpected(std::move(decoded.error()));
    const auto stable = fstat(file.get(), &info) == 0 && sourceIdentity(info) == source;
    if (!*decoded) {
        if (!stable)
            return std::unexpected("Read HEIC: source changed during scheduled refresh");
        return std::nullopt;
    }
    auto&      image          = **decoded;
    const auto followingFrame = sequential ? std::optional{(image.publicFrame + 1) % image.imageCount} : std::nullopt;
    const auto identity       = stable ? std::optional{SWallpaperIdentity{source, image.selectedId}} : std::nullopt;
    return SDecodedWallpaper{setting, image.width, image.height, image.stride, std::move(image.rgba), followingFrame, identity};
}

CWallpaperLoader::CWallpaperLoader(TConfigPath configPath, TRandomFrame randomFrame, TLocalTime localTime, TDarkPreference darkPreference) :
    m_configPath(std::move(configPath)), m_randomFrame(std::move(randomFrame)), m_localTime(std::move(localTime)), m_darkPreference(std::move(darkPreference)),
    m_event(eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)) {
    if (!m_event.isValid())
        throw std::system_error(errno, std::generic_category(), "hyprheic: eventfd");
    m_worker = std::jthread{[this](std::stop_token stop) { run(stop); }};
}

CWallpaperLoader::~CWallpaperLoader() {
    // jthread requests stop and joins before any queue or descriptor member is destroyed.
    ;
}

int CWallpaperLoader::fd() const {
    return m_event.get();
}

std::string CWallpaperLoader::newGeneration() {
    // A static counter could reset when the compositor dlcloses the module.
    std::array<std::uint64_t, 2> generation{};
    ssize_t                      count = 0;
    do {
        count = getrandom(generation.data(), sizeof(generation), GRND_NONBLOCK);
    } while (count < 0 && errno == EINTR);
    if (count < 0)
        throw std::system_error(errno, std::generic_category(), "hyprheic: request generation");
    if (std::cmp_not_equal(count, sizeof(generation)))
        throw std::runtime_error("hyprheic: incomplete request generation");
    return std::format("{:016x}{:016x}", generation[0], generation[1]);
}

std::string CWallpaperLoader::acknowledgment(TId id) const {
    return "queued " + m_generation + ':' + std::to_string(id);
}

std::string CWallpaperLoader::command(std::string_view request, const std::vector<std::string>& connectedOutputs) {
    if (request.starts_with("hyprheic status ")) {
        const auto token     = request.substr(std::string_view{"hyprheic status "}.size());
        const auto delimiter = token.find(':');
        if (delimiter == std::string_view::npos || token.substr(0, delimiter) != m_generation)
            return "unknown";
        const auto id = parseRequestSequence(token.substr(delimiter + 1));
        return id ? status(*id) : "unknown";
    }
    if (request == "hyprheic status")
        return "unknown";
    if (request == "hyprheic reload")
        return acknowledgment(enqueue(connectedOutputs, eLoadMode::RESTORE));
    if (request == "hyprheic refresh")
        return m_pendingRefresh ? "busy" : acknowledgment(enqueue(connectedOutputs, eLoadMode::REFRESH));
    if (request.starts_with("hyprheic reload ")) {
        const auto output = request.substr(std::string_view{"hyprheic reload "}.size());
        if (!validReloadOutput(output))
            return "failed expected a single output name";
        if (std::ranges::find(connectedOutputs, output) == connectedOutputs.end())
            return acknowledgment(enqueue({}, eLoadMode::SINGLE, "output is not connected"));
        return acknowledgment(enqueue({std::string{output}}, eLoadMode::SINGLE));
    }
    return "failed usage: hyprheic reload [OUTPUT], hyprheic refresh, or hyprheic status REQUEST";
}

void CWallpaperLoader::restore(const std::vector<std::string>& outputs) {
    if (!outputs.empty())
        enqueue(outputs, eLoadMode::RESTORE);
}

CWallpaperLoader::TId CWallpaperLoader::enqueue(const std::vector<std::string>& outputs, eLoadMode mode, std::string error) {
    const auto id = ++m_lastId;
    m_requests.emplace(id, SRequest{.remaining = outputs.size(), .mode = mode, .failure = std::move(error)});
    if (mode == eLoadMode::REFRESH)
        m_pendingRefresh = id;
    if (outputs.empty()) {
        remember(id);
        return id;
    }

    {
        const std::scoped_lock lock{m_mutex};
        for (const auto& output : outputs) {
            if (mode == eLoadMode::REFRESH && m_latest.contains(output)) {
                complete(id, output, {});
                continue;
            }
            m_deferred.erase(output);
            if (const auto old = m_latest.find(output); old != m_latest.end())
                complete(old->second, output, {}, {}, true);
            m_latest.emplace(output, id);
            SJob job{.id = id, .output = output, .mode = mode, .adopted = {}};
            if (mode == eLoadMode::REFRESH) {
                if (const auto current = m_adopted.find(output); current != m_adopted.end())
                    job.adopted = current->second;
            }
            m_jobs.insert_or_assign(output, std::move(job));
        }
    }
    m_ready.notify_one();
    return id;
}

void CWallpaperLoader::removeOutput(const std::string& output) {
    m_adopted.erase(output);
    m_deferred.erase(output);
    if (const auto current = m_latest.find(output); current != m_latest.end()) {
        const auto id = current->second;
        complete(id, output, m_requests.at(id).mode == eLoadMode::REFRESH ? "" : "output disconnected before application");
    }
    const std::scoped_lock lock{m_mutex};
    m_jobs.erase(output);
}

void CWallpaperLoader::remember(TId id) {
    if (m_pendingRefresh == id)
        m_pendingRefresh.reset();
    constexpr std::size_t HISTORY = 128;
    m_completed.push_back(id);
    if (m_completed.size() > HISTORY) {
        m_requests.erase(m_completed.front());
        m_completed.pop_front();
    }
}

void CWallpaperLoader::complete(TId id, const std::string& output, std::string error, std::string path, bool superseded) {
    if (const auto latest = m_latest.find(output); latest != m_latest.end() && latest->second == id)
        m_latest.erase(latest);
    auto& entry = m_requests.at(id);
    entry.superseded |= superseded;
    if (!error.empty() && entry.failure.empty())
        entry.failure = std::move(error);
    if (entry.mode == eLoadMode::SINGLE) {
        entry.output = output;
        entry.path   = std::move(path);
    }
    if (--entry.remaining == 0)
        remember(id);
}

std::string CWallpaperLoader::status(TId id) const {
    const auto it = m_requests.find(id);
    if (it == m_requests.end())
        return "unknown";
    const auto& request = it->second;
    if (request.mode != eLoadMode::REFRESH && request.superseded)
        return "superseded";
    if (request.remaining)
        return "pending";
    if (!request.failure.empty())
        return "failed " + request.failure;
    if (request.mode == eLoadMode::REFRESH)
        return request.superseded ? "superseded" : "refreshed";
    return request.mode == eLoadMode::RESTORE ? "applied" : "applied\n" + request.output + '\n' + request.path;
}

std::optional<SWallpaperDiagnostic> CWallpaperLoader::resume(const std::string& output, const TApply& apply) {
    auto staged = m_deferred.extract(output);
    return staged.empty() ? std::nullopt : publish(staged.mapped(), apply);
}

std::optional<SWallpaperDiagnostic> CWallpaperLoader::dispatchReady(const TApply& apply) {
    std::uint64_t counter  = 0;
    ssize_t       readSize = 0;
    do {
        readSize = read(fd(), &counter, sizeof(counter));
    } while (readSize < 0 && errno == EINTR);

    std::optional<SResult> result;
    std::optional<SSaved>  saved;
    {
        const std::scoped_lock lock{m_mutex};
        result.swap(m_result);
        saved.swap(m_saved);
        m_dispatching = result.has_value();
    }
    if (saved) {
        m_ready.notify_one();
        complete(saved->job.id, saved->job.output, {}, std::move(saved->path));
        if (!saved->diagnostic.empty())
            return SWallpaperDiagnostic{eWallpaperDiagnostic::SAVE, saved->job.id, std::move(saved->job.output), std::move(saved->diagnostic)};
        return {};
    }
    if (!result)
        return {};

    // Don't let the worker read another job until this callback returns the cursor, if any.
    const auto finishDispatch = [this](CWallpaperLoader*) {
        const std::scoped_lock lock{m_mutex};
        m_dispatching = false;
        m_ready.notify_one();
    };
    const std::unique_ptr<CWallpaperLoader, decltype(finishDispatch)> dispatch{this, finishDispatch};
    return publish(*result, apply);
}

std::optional<SWallpaperDiagnostic> CWallpaperLoader::publish(SResult& result, const TApply& apply) {
    const auto& output = result.job.output;
    const auto  id     = result.job.id;
    const auto  latest = m_latest.find(output);
    if (latest == m_latest.end() || latest->second != id)
        return {};

    if (!result.loaded) {
        auto diagnostic = std::move(result.loaded.error());
        complete(id, output, diagnostic.detail);
        return diagnostic;
    }
    auto& update = *result.loaded;
    if (std::holds_alternative<SKeepWallpaper>(update)) {
        complete(id, output, {});
        return {};
    }
    // Keep the existing callback contract: an empty image requests removal.
    std::optional<SDecodedWallpaper> image;
    if (auto* replacement = std::get_if<SDecodedWallpaper>(&update))
        image.emplace(std::move(*replacement));
    auto [error, disconnected, deferred] = apply(output, image);
    if (deferred && image && error.empty()) {
        auto key = output;
        update.emplace<SDecodedWallpaper>(std::move(*image));
        m_deferred.insert_or_assign(std::move(key), std::move(result));
        return {};
    }
    if (error.empty()) {
        if (image && image->identity)
            m_adopted.insert_or_assign(output, SAdopted{image->setting.scale, *image->identity});
        else
            m_adopted.erase(output);
    }
    if (image && error.empty() && image->followingFrame) {
        m_latest.erase(latest); // A new request cannot supersede a frame already applied.
        const std::scoped_lock lock{m_mutex};
        m_advances.emplace_back(std::move(result.job), std::move(image->setting), *image->followingFrame, std::move(result.configPath));
        m_ready.notify_one();
        return {};
    }
    complete(id, output, error, image && error.empty() ? std::move(image->setting.path) : std::string{});
    if (!error.empty())
        return SWallpaperDiagnostic{disconnected ? eWallpaperDiagnostic::DISCONNECTED : eWallpaperDiagnostic::APPLY, id, output, std::move(error)};
    return {};
}

void CWallpaperLoader::run(std::stop_token stop) {
    TId                                              lastId = 0;
    std::expected<TWallpaperSelections, std::string> config;
    std::filesystem::path                            configPath;
    std::optional<std::expected<std::chrono::seconds, std::string>> refreshTime;
    for (;;) {
        SJob                    job;
        std::optional<SAdvance> advance;
        {
            std::unique_lock lock{m_mutex};
            m_ready.wait(lock, stop, [this] { return !m_dispatching && !m_saved && !m_result && (!m_advances.empty() || !m_jobs.empty()); });
            if (!m_advances.empty()) {
                advance.emplace(std::move(m_advances.front()));
                m_advances.pop_front();
            } else if (stop.stop_requested())
                return;
            else {
                const auto next = std::ranges::min_element(m_jobs, {}, [](const auto& item) { return item.second.id; });
                job             = std::move(next->second);
                m_jobs.erase(next);
            }
        }
        if (advance) {
            std::string diagnostic;
            try {
                advanceFrame(advance->configPath, advance->job.output, advance->setting, advance->frame);
            } catch (const std::exception& e) { diagnostic = "Wallpaper applied but could not save the next frame: " + std::string{e.what()}; }
            if (stop.stop_requested())
                continue;
            {
                const std::scoped_lock lock{m_mutex};
                m_saved.emplace(std::move(advance->job), std::move(advance->setting.path), std::move(diagnostic));
            }
            signalReady();
            continue;
        }

        TLoaded loaded{SKeepWallpaper{}};
        try {
            if (lastId != job.id) {
                lastId = job.id;
                refreshTime.reset();
                try {
                    configPath = m_configPath();
                    config     = readSelections(configPath);
                } catch (const std::exception& e) { config = std::unexpected(e.what()); }
            }
            if (!config)
                loaded = std::unexpected(SWallpaperDiagnostic{eWallpaperDiagnostic::CONFIG, job.id, {}, config.error()});
            else if (const auto entry = config->find(job.output); entry != config->end()) {
                const bool refresh = job.mode == eLoadMode::REFRESH;
                if (!refresh || entry->second.progress == eWallpaperProgress::TIME) {
                    const auto clock = [&] {
                        if (!refresh)
                            return m_localTime ? m_localTime() : localTimeOfDay();
                        if (!refreshTime) {
                            try {
                                refreshTime.emplace(m_localTime ? m_localTime() : localTimeOfDay());
                            } catch (const std::exception& e) { refreshTime.emplace(std::unexpected(e.what())); }
                        }
                        if (!*refreshTime)
                            throw std::runtime_error(refreshTime->error());
                        return **refreshTime;
                    };
                    const auto& setting = entry->second;
                    const auto  adopted = job.adopted && job.adopted->scale == setting.scale ? std::optional{job.adopted->identity} : std::nullopt;
                    if (auto image = decodeWallpaper(setting, m_randomFrame, clock, m_darkPreference, adopted); !image)
                        loaded = std::unexpected(SWallpaperDiagnostic{eWallpaperDiagnostic::LOAD, job.id, job.output, job.output + ": " + image.error()});
                    else if (*image)
                        loaded = std::move(**image);
                }
            } else if (job.mode == eLoadMode::SINGLE)
                loaded = std::unexpected(SWallpaperDiagnostic{eWallpaperDiagnostic::UNCONFIGURED, job.id, job.output, "no saved wallpaper for " + job.output});
            else if (job.mode == eLoadMode::RESTORE)
                loaded = SRemoveWallpaper{};
        } catch (const std::exception& e) { loaded = std::unexpected(SWallpaperDiagnostic{eWallpaperDiagnostic::LOAD, job.id, job.output, e.what()}); }

        if (stop.stop_requested())
            continue; // Discard the decode, but finish any adopted cursor saves.
        {
            const std::scoped_lock lock{m_mutex};
            m_result.emplace(std::move(job), std::move(loaded), configPath);
        }
        signalReady();
    }
}

void CWallpaperLoader::signalReady() const {
    constexpr std::uint64_t WAKE    = 1;
    ssize_t                 written = 0;
    do {
        written = write(fd(), &WAKE, sizeof(WAKE));
    } while (written < 0 && errno == EINTR);
}
