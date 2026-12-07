#include "desktop-appearance.hpp"

#include <gio/gio.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <ranges>
#include <string>
#include <string_view>
#include <thread>

using namespace std::chrono_literals;
using namespace std::string_view_literals;

static constexpr auto PORTAL_NAME          = "org.freedesktop.portal.Desktop";
static constexpr auto PORTAL_PATH          = "/org/freedesktop/portal/desktop";
static constexpr auto SETTINGS_INTERFACE   = "org.freedesktop.portal.Settings";
static constexpr auto APPEARANCE_NAMESPACE = "org.freedesktop.appearance";
static constexpr auto LOOKUP_TIMEOUT       = 500ms;

using VariantPtr = std::unique_ptr<GVariant, decltype(&g_variant_unref)>;

static std::string localSessionBusAddress() {
    if (const auto* address = g_getenv("DBUS_SESSION_BUS_ADDRESS"); address && *address) {
        // Avoid uncancellable autolaunch and nonlocal transports for this optional lookup.
        if (std::ranges::all_of(std::string_view{address} | std::views::split(';'), [](const auto& entry) { return std::string_view{entry}.starts_with("unix:"); }))
            return address;
        return {};
    }

    const auto* runtimeDirectory = g_getenv("XDG_RUNTIME_DIR");
    if (!runtimeDirectory || *runtimeDirectory != '/')
        return {};

    const auto                                     path = std::string{runtimeDirectory} + "/bus";
    const std::unique_ptr<char, decltype(&g_free)> escaped{g_dbus_address_escape_value(path.c_str()), g_free};
    return std::string{"unix:path="} + escaped.get();
}

static gboolean allowExternalAuthentication(GDBusAuthObserver*, const gchar* mechanism, gpointer) {
    return "EXTERNAL"sv == mechanism;
}

static VariantPtr readSettings(const std::string& address) {
    const std::unique_ptr<GCancellable, decltype(&g_object_unref)> cancel{g_cancellable_new(), g_object_unref};
    std::mutex                                                     mutex;
    std::condition_variable_any                                    timer;
    const auto                                                     deadline = std::chrono::steady_clock::now() + LOOKUP_TIMEOUT;
    const std::jthread                                             watchdog{[&](std::stop_token stop) {
        std::unique_lock lock{mutex};
        timer.wait_until(lock, stop, deadline, [] { return false; });
        if (!stop.stop_requested())
            g_cancellable_cancel(cancel.get());
    }};

    // Use a private connection (exit-on-close defaults to false). Restrict Unix auth to
    // EXTERNAL to avoid synchronous cookie-file access. Register with the bus explicitly:
    // GDBus's MESSAGE_BUS_CONNECTION constructor flag uses an uncancellable Hello.
    const std::unique_ptr<GDBusAuthObserver, decltype(&g_object_unref)> observer{g_dbus_auth_observer_new(), g_object_unref};
    g_signal_connect(observer.get(), "allow-mechanism", G_CALLBACK(allowExternalAuthentication), nullptr);
    const std::unique_ptr<GDBusConnection, decltype(&g_object_unref)> connection{
        g_dbus_connection_new_for_address_sync(address.c_str(), G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT, observer.get(), cancel.get(), nullptr), g_object_unref};
    if (!connection)
        return {nullptr, g_variant_unref};

    const VariantPtr registered{g_dbus_connection_call_sync(connection.get(), "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "Hello", nullptr,
                                                            G_VARIANT_TYPE("(s)"), G_DBUS_CALL_FLAGS_NONE, -1, cancel.get(), nullptr),
                                g_variant_unref};
    if (!registered)
        return {nullptr, g_variant_unref};

    constexpr std::array namespaces{APPEARANCE_NAMESPACE, static_cast<const char*>(nullptr)};
    return {g_dbus_connection_call_sync(connection.get(), PORTAL_NAME, PORTAL_PATH, SETTINGS_INTERFACE, "ReadAll", g_variant_new("(^as)", namespaces.data()),
                                        G_VARIANT_TYPE("(a{sa{sv}})"), G_DBUS_CALL_FLAGS_NONE, -1, cancel.get(), nullptr),
            g_variant_unref};
}

std::optional<Hyprheic::eWallpaperAppearance> Hyprheic::readDesktopAppearance() {
    const auto address = localSessionBusAddress();
    if (address.empty())
        return std::nullopt;

    const auto reply = readSettings(address);
    if (!reply)
        return std::nullopt;

    const VariantPtr namespaces{g_variant_get_child_value(reply.get(), 0), g_variant_unref};
    const VariantPtr appearance{g_variant_lookup_value(namespaces.get(), APPEARANCE_NAMESPACE, G_VARIANT_TYPE_VARDICT), g_variant_unref};
    std::uint32_t    scheme = 0;
    if (!appearance || !g_variant_lookup(appearance.get(), "color-scheme", "u", &scheme))
        return std::nullopt;

    if (scheme == 1)
        return eWallpaperAppearance::DARK;
    if (scheme == 2)
        return eWallpaperAppearance::LIGHT;
    return std::nullopt;
}
