#include <hyprland/src/plugins/PluginAPI.hpp>
#include <hyprland/src/Compositor.hpp>
#include <hyprland/src/event/EventBus.hpp>
#include <hyprland/src/render/OpenGL.hpp>
#include <hyprland/src/render/Renderer.hpp>
#include <hyprland/src/render/pass/RectPassElement.hpp>
#include <hyprland/src/render/pass/TexPassElement.hpp>
#include <hyprland/src/state/MonitorState.hpp>
#include <wayland-server-core.h>

#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <print>
#include <stdexcept>
#include <string_view>

// Satisfy the SDK's inline globals without starting compositor subsystems.
Log::CLogger::CLogger() = default;

CHyprColor::CHyprColor(float red, float green, float blue, float alpha) : r(red), g(green), b(blue), a(alpha), m_okLab{} {
    ;
}

CHyprColor::CHyprColor() : CHyprColor(0.F, 0.F, 0.F, 0.F) {
    ;
}

CHyprColor::CHyprColor(std::uint64_t) : CHyprColor() {
    ;
}

const NColorManagement::SPCPRimaries& NColorManagement::getPrimaries(ePrimaries) {
    static const SPCPRimaries empty{};
    return empty;
}

WP<const NColorManagement::CImageDescription> NColorManagement::CImageDescription::from(const SImageDescription&) {
    return {};
}

static const char*                hostHash = nullptr;
static SP<IPC::Socket1::SCommand> command;

CCompositor::CCompositor(bool) : m_wlEventLoop(wl_event_loop_create()) {
    ;
}

CCompositor::~CCompositor() {
    if (m_wlEventLoop)
        wl_event_loop_destroy(m_wlEventLoop);
}

APICALL SP<IPC::Socket1::SCommand> HyprlandAPI::registerHyprCtlCommand(HANDLE, IPC::Socket1::SCommand cmd) {
    command = makeShared<IPC::Socket1::SCommand>(std::move(cmd));
    return command;
}

APICALL bool HyprlandAPI::unregisterHyprCtlCommand(HANDLE, SP<IPC::Socket1::SCommand> cmd) {
    if (command != cmd)
        return false;
    command.reset();
    return true;
}

APICALL bool HyprlandAPI::addNotificationV2(HANDLE, const std::unordered_map<std::string, std::any>&) {
    std::abort();
}

IPC::Socket1::SResponse::SResponse(std::string response, eReplyMode mode) : result(std::move(response)), mode(mode) {
    ;
}

UP<Event::CEventBus>& Event::bus() {
    static auto events = makeUnique<CEventBus>();
    return events;
}

UP<State::CMonitorStateTracker>& State::monitorState() {
    static UP<CMonitorStateTracker> noMonitors;
    return noMonitors;
}

// Resolve the real module's renderer imports eagerly, but never pretend to render in the ABI test.
// Define the SDK's out-of-line virtuals so the compiler emits genuine RTTI for UBSan.
State::CMonitorQuery State::IMonitorStateTracker::query() const {
    std::abort();
}
bool State::IMonitorStateTracker::contains(PHLMONITOR) const {
    std::abort();
}
const std::vector<PHLMONITOR>& State::CMonitorStateTracker::allMonitors() const {
    std::abort();
}
const std::vector<PHLMONITOR>& State::CMonitorStateTracker::monitors() const {
    std::abort();
}
bool Render::ITexture::ok() {
    std::abort();
}
bool Render::ITexture::isDMA() {
    std::abort();
}
Render::IHyprRenderer::~IHyprRenderer() {
    std::abort();
}
void Render::IHyprRenderer::abortRender() {
    std::abort();
}
SP<Render::IRenderbuffer> Render::IHyprRenderer::getOrCreateRenderbuffer(SP<Aquamarine::IBuffer>, uint32_t) {
    std::abort();
}
void Render::IHyprRenderer::bindFB(CRenderContext&, SP<IFramebuffer>) {
    std::abort();
}
SP<Render::ITexture> Render::IHyprRenderer::createTexture(SP<Aquamarine::IBuffer>, bool) {
    std::abort();
}
SP<Render::ITexture> Render::IHyprRenderer::renderText(const std::string&, CHyprColor, int, bool, const std::string&, int, int) {
    std::abort();
}
// The SDK requires an rvalue reference even though this stub never renders.
// NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
SP<Render::ITexture> Render::IHyprRenderer::renderText(Hyprgraphics::CTextResource::STextResourceData&&) {
    std::abort();
}
bool Render::IHyprRenderer::shouldUseNewBlurOptimizations(CRenderContext&, PHLLS, PHLWINDOW) {
    std::abort();
}
SP<Render::ITexture> Render::IHyprRenderer::getBlurTexture(PHLMONITORREF) {
    std::abort();
}
Monitor::CMonitor::~CMonitor() {
    std::abort();
}
MONITORID Monitor::CMonitor::id() const {
    std::abort();
}
std::string_view Monitor::CMonitor::name() const {
    std::abort();
}
std::string_view Monitor::CMonitor::description() const {
    std::abort();
}
std::string_view Monitor::CMonitor::shortDescription() const {
    std::abort();
}
bool Monitor::CMonitor::matchesStaticSelector(std::string_view) const {
    std::abort();
}
Vector2D Monitor::CMonitor::position() const {
    std::abort();
}
Vector2D Monitor::CMonitor::size() const {
    std::abort();
}
Vector2D Monitor::CMonitor::pixelSize() const {
    std::abort();
}
Vector2D Monitor::CMonitor::transformedSize() const {
    std::abort();
}
float Monitor::CMonitor::scale() const {
    std::abort();
}
Hyprutils::Math::eTransform Monitor::CMonitor::transform() const {
    std::abort();
}
CBox Monitor::CMonitor::logicalBox() const {
    std::abort();
}
CBox Monitor::CMonitor::logicalBoxMinusReserved() const {
    std::abort();
}
Vector2D Monitor::CMonitor::middle() const {
    std::abort();
}
void Monitor::CMonitor::moveTo(const Vector2D&) {
    std::abort();
}
bool Monitor::CMonitor::enabled() const {
    std::abort();
}
bool Monitor::CMonitor::hasOutput() const {
    std::abort();
}
SP<Aquamarine::IOutput> Monitor::CMonitor::output() const {
    std::abort();
}
std::optional<Vector2D> Monitor::CMonitor::explicitPosition() const {
    std::abort();
}
Config::eAutoDirs Monitor::CMonitor::autoDirection() const {
    std::abort();
}
Vector2D Monitor::CMonitor::xwaylandPosition() const {
    std::abort();
}
float Monitor::CMonitor::xwaylandScale() const {
    std::abort();
}
void Monitor::CMonitor::setXWaylandPosition(const Vector2D&) {
    std::abort();
}
void Monitor::CMonitor::setXWaylandScale(float) {
    std::abort();
}

void Log::CLogger::log(Hyprutils::CLI::eLogLevel, const std::string_view&) {
    std::abort();
}
void Log::CLogger::log(Hyprutils::CLI::eLogLevel, const std::string_view, const std::string_view) {
    std::abort();
}
bool Monitor::CMonitor::isMirror() {
    std::abort();
}
void Render::IHyprRenderer::damageMonitor(PHLMONITOR) {
    std::abort();
}
// This SDK stub must abort rather than take ownership of the render pass.
// NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
void Render::IHyprRenderer::addPassElement(CRenderContext&, UP<IPassElement>&&) {
    std::abort();
}
void Render::GL::CHyprOpenGLImpl::makeEGLCurrent() {
    std::abort();
}
std::vector<UP<IPassElement>> IPassElement::draw(Render::CRenderContext&) {
    std::abort();
}
void IPassElement::discard(Render::CRenderContext&) {
    std::abort();
}
bool IPassElement::undiscardable(Render::CRenderContext&) {
    std::abort();
}
std::optional<CBox> IPassElement::boundingBox(Render::CRenderContext&) {
    std::abort();
}
CRegion IPassElement::opaqueRegion(Render::CRenderContext&) {
    std::abort();
}
bool IPassElement::disableSimplification(Render::CRenderContext&) {
    std::abort();
}
bool IPassElement::requiresFullDamage(Render::CRenderContext&) {
    std::abort();
}
// This SDK stub must abort rather than take ownership of the render data.
// NOLINTNEXTLINE(cppcoreguidelines-rvalue-reference-param-not-moved)
CTexPassElement::CTexPassElement(SRenderData&&) {
    std::abort();
}
bool CTexPassElement::needsLiveBlur(Render::CRenderContext&) {
    std::abort();
}
bool CTexPassElement::needsPrecomputeBlur(Render::CRenderContext&) {
    std::abort();
}
std::optional<CBox> CTexPassElement::boundingBox(Render::CRenderContext&) {
    std::abort();
}
CRegion CTexPassElement::opaqueRegion(Render::CRenderContext&) {
    std::abort();
}
void CTexPassElement::discard(Render::CRenderContext&) {
    std::abort();
}
CRectPassElement::CRectPassElement(const SRectData&) {
    std::abort();
}
bool CRectPassElement::needsLiveBlur(Render::CRenderContext&) {
    std::abort();
}
bool CRectPassElement::needsPrecomputeBlur(Render::CRenderContext&) {
    std::abort();
}
std::optional<CBox> CRectPassElement::boundingBox(Render::CRenderContext&) {
    std::abort();
}
CRegion CRectPassElement::opaqueRegion(Render::CRenderContext&) {
    std::abort();
}

APICALL EXPORT const char* __hyprland_api_get_hash() {
    return hostHash;
}

int main(int argc, char** argv) try {
    if (argc != 2 || (std::string_view{argv[1]} != "match" && std::string_view{argv[1]} != "mismatch")) {
        std::println(stderr, "Usage: {} <match|mismatch>", argv[0]);
        return 1;
    }

    const bool expectMatch = std::string_view{argv[1]} == "match";
    hostHash               = expectMatch ? __hyprland_api_get_client_hash() : "mismatched-test-abi";
    // Leave the host unset on mismatch so any premature runtime initialization fails the test.
    if (expectMatch)
        g_pCompositor = makeUnique<CCompositor>();

    const auto                                   closeModule = [](void* handle) { dlclose(handle); };
    std::unique_ptr<void, decltype(closeModule)> plugin{dlopen(HYPRHEIC_TEST_PLUGIN_PATH, RTLD_NOW | RTLD_LOCAL)};
    if (!plugin) {
        std::println(stderr, "Could not load {}: {}", HYPRHEIC_TEST_PLUGIN_PATH, dlerror());
        return 1;
    }

    const auto init = reinterpret_cast<PPLUGIN_INIT_FUNC>(dlsym(plugin.get(), PLUGIN_INIT_FUNC_STR));
    if (!init) {
        std::println(stderr, "Could not resolve {}: {}", PLUGIN_INIT_FUNC_STR, dlerror());
        return 1;
    }

    try {
        const auto info = init(plugin.get());
        if (!expectMatch) {
            std::println(stderr, "Initialization accepted a mismatched ABI");
            return 1;
        }
        const auto exit = reinterpret_cast<PPLUGIN_EXIT_FUNC>(dlsym(plugin.get(), PLUGIN_EXIT_FUNC_STR));
        if (!exit || info.name != "hyprheic" || !command || command->name != "hyprheic ") {
            if (exit)
                exit();
            std::println(stderr, "Matching module did not register its command and cleanup hook");
            return 1;
        }
        const auto reply  = std::get<std::string>(command->handler({.command = "hyprheic reload DP-absent"}).result);
        const auto status = reply.starts_with("queued ") ? std::get<std::string>(command->handler({.command = "hyprheic status " + reply.substr(7)}).result) : reply;
        exit();
        if (command || status != "failed output is not connected") {
            std::println(stderr, "Unexpected command outcome or cleanup: {}", status);
            return 1;
        }
        plugin.reset();
        const std::unique_ptr<void, decltype(closeModule)> stillLoaded{dlopen(HYPRHEIC_TEST_PLUGIN_PATH, RTLD_NOW | RTLD_NOLOAD | RTLD_LOCAL)};
        if (stillLoaded) {
            std::println(stderr, "Wallpaper plugin remained resident after dlclose");
            return 1;
        }
        return 0;
    } catch (const std::runtime_error& error) {
        if (!expectMatch && std::string_view{error.what()}.contains("rebuild against the running compositor"))
            return 0;
        std::println(stderr, "Unexpected initialization error: {}", error.what());
    } catch (const std::exception& error) { std::println(stderr, "Unexpected exception from initialization: {}", error.what()); }
    return 1;
} catch (const std::exception& error) {
    std::fputs("Unexpected ABI test failure: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputc('\n', stderr);
    return 1;
} catch (...) {
    std::fputs("Unexpected non-standard exception in ABI test\n", stderr);
    return 1;
}
