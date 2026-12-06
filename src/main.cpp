#include "wallpaper-geometry.hpp"
#include "wallpaper-load.hpp"
#include "wallpaper-outputs.hpp"

// The SDK defines compositor singletons as inline variables. Their default visibility is
// necessary for ELF to bind references to the host's instances instead of private copies.
#pragma GCC visibility push(default)
#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/Texture.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/render/pass/TexPassElement.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#pragma GCC visibility pop
#include <drm_fourcc.h>
#include <wayland-server-core.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace Hyprheic {
    static PHLMONITOR findOutput(std::string_view output) {
        if (!State::monitorState())
            return {};
        const auto& outputs = State::monitorState()->monitors();
        const auto  it      = std::ranges::find_if(outputs, [output](const auto& monitor) { return monitor->m_name == output && !monitor->isMirror(); });
        return it == outputs.end() ? PHLMONITOR{} : *it;
    }

    static std::vector<std::string> connectedOutputs() {
        std::vector<std::string> outputs;
        if (State::monitorState()) {
            // layoutChanged listeners need not run after Hyprland refreshes its active list.
            for (const auto& monitor : State::monitorState()->allMonitors()) {
                if (monitor->enabled() && !monitor->isMirror())
                    outputs.push_back(monitor->m_name);
            }
        }
        return outputs;
    }

    static void damageOutput(const PHLMONITOR& monitor) {
        monitor->m_blurFBDirty = true;
        g_pHyprRenderer->damageMonitor(monitor);
    }

    static std::expected<SP<Render::ITexture>, std::string> upload(SDecodedWallpaper& wallpaper) {
        auto& opengl = Render::GL::g_pHyprOpenGL;
        if (!opengl || !g_pHyprRenderer || opengl->m_eglContext == EGL_NO_CONTEXT)
            return std::unexpected("renderer is unavailable");

        // The event source runs outside a render pass, including when an opaque fullscreen client scans out directly.
        opengl->makeEGLCurrent();
        if (eglGetCurrentContext() != opengl->m_eglContext || glGetError() == GL_CONTEXT_LOST)
            return std::unexpected("renderer has no usable GL context");

        GLint limit = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
        if (limit <= 0 || std::cmp_greater(wallpaper.width, limit) || std::cmp_greater(wallpaper.height, limit))
            return std::unexpected("HEIC exceeds the GPU texture size limit");

        // DRM ABGR8888 is RGBA byte order on the little-endian GL renderer. The worker supplies opaque pixels.
        const Vector2D size{static_cast<int>(wallpaper.width), static_cast<int>(wallpaper.height)};
        auto           texture = g_pHyprRenderer->createTexture(DRM_FORMAT_ABGR8888, wallpaper.rgba.data(), wallpaper.stride, size, false, true);
        const auto     error   = glGetError(); // A generated texture name alone doesn't prove that glTexImage2D succeeded.
        if (!texture || !texture->ok() || error != GL_NO_ERROR)
            return std::unexpected("GPU texture upload failed");

        // Hyprland's GL debugging can consume glTexImage2D errors. Reupload the last pixel
        // through an unwrapped GLES call to check that storage was allocated, even on GLES 3.0.
        texture->bind();
        glTexSubImage2D(GL_TEXTURE_2D, 0, static_cast<int>(size.x) - 1, static_cast<int>(size.y) - 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                        wallpaper.rgba.data() + wallpaper.rgba.size() - 4);
        const auto storageError = glGetError();
        texture->unbind();
        if (storageError != GL_NO_ERROR)
            return std::unexpected("GPU texture storage is unavailable");
        return texture;
    }
}

namespace {
    using namespace Hyprheic;

    class CWallpaperPlugin {
      public:
        explicit CWallpaperPlugin(HANDLE handle) : m_handle(handle) {
            m_source.reset(wl_event_loop_add_fd(g_pCompositor->m_wlEventLoop, m_loader.fd(), WL_EVENT_READABLE, &onReady, this));
            if (!m_source)
                throw std::runtime_error("hyprheic: could not watch wallpaper loader");

            auto& events = Event::bus()->m_events;
            m_render     = events.render.stage.listen([this](const auto& event) { render(event); });
            m_layout     = events.monitor.layoutChanged.listen([this] { reconcileOutputs(); });
            m_added      = events.monitor.added.listen([this](const PHLMONITOR&) { reconcileOutputs(); });
            m_removed    = events.monitor.removed.listen([this](const PHLMONITOR& monitor) { reconcileOutputs(monitor->m_name); });

            reconcileOutputs();
            m_command = HyprlandAPI::registerHyprCtlCommand(m_handle,
                                                            {
                                                                .name  = "hyprheic ",
                                                                .match = IPC::Socket1::COMMAND_MATCH_PREFIX,
                                                                .handler =
                                                                    [this](const IPC::Socket1::SRequest& request) {
                                                                        const auto outputs =
                                                                            request.command.starts_with("hyprheic reload") ? connectedOutputs() : std::vector<std::string>{};
                                                                        return m_loader.command(request.command, outputs);
                                                                    },
                                                            });
            if (!m_command)
                throw std::runtime_error("hyprheic: could not register reload and status commands");
        }

        ~CWallpaperPlugin() {
            HyprlandAPI::unregisterHyprCtlCommand(m_handle, m_command);
            m_source.reset();
            m_layout.reset();
            m_removed.reset();
            m_added.reset();
            m_render.reset();
            if (!g_pCompositor->m_isShuttingDown && g_pHyprRenderer) {
                for (const auto& [output, wallpaper] : m_wallpapers) {
                    if (const auto monitor = findOutput(output))
                        damageOutput(monitor);
                }
            }
        }

      private:
        struct SCachedWallpaper {
            SP<Render::ITexture> texture;
            eWallpaperScale      scale;
        };

        void reconcileOutputs(std::string_view removing = {}) {
            const auto        outputs = connectedOutputs();
            TWallpaperOutputs next(outputs.begin(), outputs.end());
            if (!removing.empty())
                next.erase(std::string{removing});
            auto added = reconcileWallpaperOutputs(m_activeOutputs, std::move(next), [this](const auto& output) {
                m_loader.removeOutput(output);
                m_wallpapers.erase(output);
            });
            if (!added.empty())
                m_loader.restore(added);
        }

        static int onReady(int, std::uint32_t, void* data) {
            auto&      self  = *static_cast<CWallpaperPlugin*>(data);
            const auto error = self.m_loader.dispatchReady([&self](const auto& output, auto& image) { return self.apply(output, image); });
            if (error)
                self.report(*error);
            return 0;
        }

        void report(const SWallpaperDiagnostic& diagnostic) {
            if (diagnostic.kind == eWallpaperDiagnostic::SAVE)
                LOG(Log::WARN, "hyprheic: {}: {}", diagnostic.output, diagnostic.detail);
            else
                LOG(Log::WARN, "hyprheic: {}", diagnostic.detail);

            // Hyprland's overlay itself needs the renderer to display a notification.
            if (!g_pHyprRenderer || g_pCompositor->m_isShuttingDown)
                return;
            const auto message = wallpaperFailureToast(diagnostic, m_lastConfigToast);
            if (!message)
                return;
            constexpr std::uint64_t TOAST_MS = 6500;
            if (!HyprlandAPI::addNotificationV2(m_handle,
                                                {
                                                    {"text", *message},
                                                    {"time", TOAST_MS},
                                                    {"color", CHyprColor{0}},
                                                    {"icon", diagnostic.kind == eWallpaperDiagnostic::SAVE ? ICON_WARNING : ICON_ERROR},
                                                }))
                LOG(Log::WARN, "hyprheic: could not display notification");
        }

        SWallpaperApplyResult apply(const std::string& output, std::optional<SDecodedWallpaper>& image) {
            const auto monitor = findOutput(output);
            if (!monitor || !g_pHyprRenderer)
                return {"output is no longer available: " + output, !monitor};
            if (!image) {
                if (m_wallpapers.erase(output))
                    damageOutput(monitor);
                return {};
            }
            auto texture = upload(*image);
            if (!texture)
                return {output + ": " + texture.error()};
            m_wallpapers.insert_or_assign(output, SCachedWallpaper{std::move(*texture), image->setting.scale});
            damageOutput(monitor);
            return {};
        }

        void render(const Event::SRenderStageEvent& event) const {
            if (event.stage != RENDER_POST_WALLPAPER || !event.context || !event.monitor || event.monitor->isMirror())
                return;
            const auto entry = m_wallpapers.find(event.monitor->m_name);
            if (entry == m_wallpapers.end())
                return;

            auto& ctx                    = event.context->get();
            const auto& [texture, scale] = entry->second;
            const auto output            = event.monitor->m_transformedSize;
            const auto geometry          = wallpaperBox(texture->m_size.x, texture->m_size.y, output.x, output.y, scale);
            if (geometry.width <= 0 || geometry.height <= 0)
                return;

            const CBox viewport{{}, output};
            if (scale == eWallpaperScale::LETTERBOX) {
                CRectPassElement::SRectData bars;
                bars.box   = viewport;
                bars.color = CHyprColor{0.F, 0.F, 0.F, 1.F};
                Render::IHyprRenderer::addPassElement(ctx, makeUnique<CRectPassElement>(bars));
            }

            CTexPassElement::SRenderData wallpaper;
            wallpaper.tex        = texture;
            wallpaper.box        = {geometry.x, geometry.y, geometry.width, geometry.height};
            wallpaper.clipRegion = viewport;
            Render::IHyprRenderer::addPassElement(ctx, makeUnique<CTexPassElement>(std::move(wallpaper)));
        }

        HANDLE                                                                                                      m_handle;
        std::map<std::string, SCachedWallpaper>                                                                     m_wallpapers;
        CWallpaperLoader                                                                                            m_loader;
        std::uint64_t                                                                                               m_lastConfigToast = 0;
        std::unique_ptr<wl_event_source, decltype([](wl_event_source* source) { wl_event_source_remove(source); })> m_source;
        CHyprSignalListener                                                                                         m_render, m_added, m_removed, m_layout;
        TWallpaperOutputs                                                                                           m_activeOutputs;
        SP<IPC::Socket1::SCommand>                                                                                  m_command;
    };
}

static std::unique_ptr<CWallpaperPlugin> plugin;

// Hyprland's PPLUGIN_API_VERSION_FUNC requires an owning std::string return value.
// NOLINTNEXTLINE(modernize-use-string-view)
APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE handle) {
    if (std::string_view{__hyprland_api_get_hash()} != __hyprland_api_get_client_hash())
        throw std::runtime_error("hyprheic: Hyprland build mismatch; rebuild against the running compositor");

    if (!g_pCompositor || !g_pCompositor->m_wlEventLoop)
        throw std::runtime_error("hyprheic: compositor event loop is unavailable");

    PLUGIN_DESCRIPTION_INFO description{
        "hyprheic",
        "Dynamic HEIF wallpaper plugin for Hyprland",
        "hyprheic contributors",
        HYPRHEIC_VERSION,
    };
    plugin = std::make_unique<CWallpaperPlugin>(handle);
    return description;
}

APICALL EXPORT void PLUGIN_EXIT() {
    plugin.reset();
}
