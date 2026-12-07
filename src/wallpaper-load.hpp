#pragma once

#include "wallpaper-config.hpp"

#include <array>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <expected>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <variant>
#include <vector>
#include <hyprutils/os/FileDescriptor.hpp>

namespace Hyprheic {
    struct SWallpaperIdentity {
        std::array<std::uint64_t, 7> source{};
        std::uint32_t                item = 0;
    };

    struct SDecodedWallpaper {
        SWallpaperSelection        setting;
        std::uint32_t              width  = 0;
        std::uint32_t              height = 0;
        std::uint32_t              stride = 0;
        std::vector<std::uint8_t>  rgba;
        std::optional<std::size_t> followingFrame;
        std::optional<SWallpaperIdentity> identity;
    };

    enum class eWallpaperDiagnostic : std::uint8_t {
        CONFIG,
        LOAD,
        APPLY,
        SAVE,
        DISCONNECTED,
        UNCONFIGURED,
    };

    struct SWallpaperDiagnostic {
        eWallpaperDiagnostic kind;
        std::uint64_t        request = 0;
        std::string          output;
        std::string          detail;
    };

    struct SWallpaperApplyResult {
        std::string error;
        bool        disconnected = false;
        bool        deferred     = false;
    };

    std::optional<std::string> wallpaperFailureToast(const SWallpaperDiagnostic& diagnostic, std::uint64_t& lastConfigToast);

    // The public API belongs to the compositor thread. The worker owns no compositor objects.
    class CWallpaperLoader {
      public:
        using TConfigPath     = std::function<std::filesystem::path()>;
        using TRandomFrame    = std::function<std::size_t(std::size_t)>;
        using TLocalTime      = std::function<std::chrono::seconds()>;
        using TDarkPreference = std::function<std::optional<bool>()>;
        using TApply          = std::function<SWallpaperApplyResult(const std::string&, std::optional<SDecodedWallpaper>&)>;

        explicit CWallpaperLoader(TConfigPath configPath = selectionConfigPath, TRandomFrame randomFrame = {}, TLocalTime localTime = {}, TDarkPreference darkPreference = {});
        ~CWallpaperLoader();

        int         fd() const;
        std::string command(std::string_view request, const std::vector<std::string>& connectedOutputs);
        void        restore(const std::vector<std::string>& outputs);
        void        removeOutput(const std::string& output);
        // The callback can defer a decoded image without publishing it. An empty image requests removal.
        std::optional<SWallpaperDiagnostic> dispatchReady(const TApply& apply);
        std::optional<SWallpaperDiagnostic> resume(const std::string& output, const TApply& apply);

      private:
        using TId = std::uint64_t;

        struct SKeepWallpaper {};
        struct SRemoveWallpaper {};
        using TWallpaperUpdate = std::variant<SKeepWallpaper, SRemoveWallpaper, SDecodedWallpaper>;
        using TLoaded          = std::expected<TWallpaperUpdate, SWallpaperDiagnostic>;

        enum class eLoadMode : std::uint8_t {
            SINGLE,
            RESTORE,
            REFRESH,
        };

        struct SAdopted {
            eWallpaperScale    scale;
            SWallpaperIdentity identity;
        };

        struct SJob {
            TId         id = 0;
            std::string output;
            eLoadMode               mode = eLoadMode::SINGLE;
            std::optional<SAdopted> adopted;
        };

        struct SResult {
            SJob                  job;
            TLoaded               loaded;
            std::filesystem::path configPath;
        };

        struct SAdvance {
            SJob                  job;
            SWallpaperSelection   setting;
            std::size_t           frame;
            std::filesystem::path configPath;
        };

        struct SSaved {
            SJob        job;
            std::string path;
            std::string diagnostic;
        };

        struct SRequest {
            std::size_t remaining  = 0;
            eLoadMode   mode       = eLoadMode::SINGLE;
            bool        superseded = false;
            std::string failure;
            std::string output;
            std::string path;
        };

        static std::string                  newGeneration();
        std::string                         acknowledgment(TId id) const;
        TId                                 enqueue(const std::vector<std::string>& outputs, eLoadMode mode, std::string error = {});
        std::string                         status(TId id) const;
        void                                complete(TId id, const std::string& output, std::string error = {}, std::string path = {}, bool superseded = false);
        void                                remember(TId id);
        std::optional<SWallpaperDiagnostic> publish(SResult& result, const TApply& apply);
        void                                run(std::stop_token stop);
        void                                signalReady() const;

        const std::string                   m_generation = newGeneration();
        TId                                 m_lastId     = 0;
        std::optional<TId>                  m_pendingRefresh;
        std::map<TId, SRequest>             m_requests;
        std::deque<TId>                     m_completed;
        std::map<std::string, TId>          m_latest;
        std::map<std::string, SResult>      m_deferred;
        std::map<std::string, SAdopted>     m_adopted;

        TConfigPath                         m_configPath;
        TRandomFrame                        m_randomFrame;
        TLocalTime                          m_localTime;
        TDarkPreference                     m_darkPreference;
        Hyprutils::OS::CFileDescriptor      m_event;
        std::mutex                          m_mutex;
        std::condition_variable_any         m_ready;
        // At most one queued job per output, plus one worker handoff and one deferred result per output.
        std::map<std::string, SJob> m_jobs;
        std::optional<SResult>      m_result;
        bool                        m_dispatching = false;
        std::deque<SAdvance>        m_advances;
        std::optional<SSaved>       m_saved;
        std::jthread                m_worker;
    };
}
