#include "../src/desktop-appearance.hpp"

#include <gio/gio.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <future>
#include <iostream>
#include <latch>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

#include <unistd.h>

using Hyprheic::eWallpaperAppearance;
using namespace std::chrono_literals;

namespace {
    constexpr auto PORTAL_NAME          = "org.freedesktop.portal.Desktop";
    constexpr auto PORTAL_PATH          = "/org/freedesktop/portal/desktop";
    constexpr auto SETTINGS_INTERFACE   = "org.freedesktop.portal.Settings";
    constexpr auto APPEARANCE_NAMESPACE = "org.freedesktop.appearance";

    template <typename T>
    using ObjectPtr  = std::unique_ptr<T, decltype(&g_object_unref)>;
    using VariantPtr = std::unique_ptr<GVariant, decltype(&g_variant_unref)>;

    void require(bool condition, std::string_view message) {
        if (!condition)
            throw std::runtime_error(std::string{message});
    }

    struct SReply {
        VariantPtr         body;
        std::atomic_uint   requests{0};
        std::atomic_bool   matched{false};
        std::atomic_bool   sent{false};
        std::promise<void> requested;
    };

    GDBusMessage* handleCall(GDBusConnection* connection, GDBusMessage* message, gboolean incoming, gpointer data) {
        if (!incoming || g_dbus_message_get_message_type(message) != G_DBUS_MESSAGE_TYPE_METHOD_CALL)
            return message;

        auto&            reply        = *static_cast<SReply*>(data);
        const auto       firstRequest = ++reply.requests == 1;
        auto*            body         = g_dbus_message_get_body(message);
        const VariantPtr expected{g_variant_ref_sink(g_variant_new("(^as)", std::array{APPEARANCE_NAMESPACE, static_cast<const char*>(nullptr)}.data())), g_variant_unref};
        reply.matched = g_strcmp0(g_dbus_message_get_path(message), PORTAL_PATH) == 0 && g_strcmp0(g_dbus_message_get_interface(message), SETTINGS_INTERFACE) == 0 &&
            g_strcmp0(g_dbus_message_get_member(message), "ReadAll") == 0 && body && g_variant_equal(body, expected.get());
        if (reply.body) {
            const ObjectPtr<GDBusMessage> response{g_dbus_message_new_method_reply(message), g_object_unref};
            g_dbus_message_set_body(response.get(), reply.body.get());
            reply.sent = g_dbus_connection_send_message(connection, response.get(), G_DBUS_SEND_MESSAGE_FLAGS_NONE, nullptr, nullptr);
        }
        if (firstRequest)
            reply.requested.set_value();
        g_object_unref(message);
        return nullptr;
    }

    enum class eReplyMode : std::uint8_t {
        NORMAL,
        TIMEOUT,
        DISCONNECT,
    };

    void requireTimeout(std::chrono::steady_clock::duration elapsed, std::string_view phase) {
        require(elapsed >= 250ms && elapsed < 2s, "Appearance lookup did not time out during " + std::string{phase});
    }

    void testPreference(GTestDBus* bus, const char* body, std::optional<eWallpaperAppearance> expected, std::string_view description, eReplyMode mode = eReplyMode::NORMAL) {
        constexpr auto                   FLAGS = static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION);
        const ObjectPtr<GDBusConnection> connection{g_dbus_connection_new_for_address_sync(g_test_dbus_get_bus_address(bus), FLAGS, nullptr, nullptr, nullptr), g_object_unref};
        require(connection != nullptr, "Cannot open fake service connection");
        const VariantPtr acquired{g_dbus_connection_call_sync(connection.get(), "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
                                                              g_variant_new("(su)", PORTAL_NAME, 0U), G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, 1000, nullptr, nullptr),
                                  g_variant_unref};
        require(acquired && g_variant_equal(acquired.get(), VariantPtr{g_variant_ref_sink(g_variant_new("(u)", 1U)), g_variant_unref}.get()), "Cannot acquire fake portal name");

        VariantPtr variant{body ? g_variant_parse(nullptr, body, nullptr, nullptr, nullptr) : nullptr, g_variant_unref};
        require(!body || variant, "Cannot parse fake Settings reply");
        auto       reply     = std::make_unique<SReply>(std::move(variant));
        auto*      state     = reply.get();
        auto       requested = reply->requested.get_future();
        const auto filter    = g_dbus_connection_add_filter(connection.get(), handleCall, reply.release(), [](gpointer data) { delete static_cast<SReply*>(data); });
        const auto start     = std::chrono::steady_clock::now();
        auto       lookup    = std::async(std::launch::async, Hyprheic::readDesktopAppearance);
        if (mode == eReplyMode::DISCONNECT) {
            require(requested.wait_for(2s) == std::future_status::ready, "No portal request before bus shutdown");
            g_test_dbus_stop(bus);
        }
        const auto actual  = lookup.get();
        const auto elapsed = std::chrono::steady_clock::now() - start;
        const bool matched = state->requests == 1 && state->matched;
        const bool replied = state->sent;
        g_dbus_connection_remove_filter(connection.get(), filter);
        if (mode != eReplyMode::DISCONNECT)
            require(g_dbus_connection_close_sync(connection.get(), nullptr, nullptr), "Cannot close fake service connection");
        while (g_main_context_iteration(nullptr, FALSE)) {}
        require(actual == expected, description);
        require(matched, "Expected one Settings.ReadAll for the appearance namespace");
        require(!body || replied, "Fake Settings reply was not sent");
        if (mode == eReplyMode::TIMEOUT)
            requireTimeout(elapsed, "Settings.ReadAll");
    }

    void testBusSetupTimeout(bool authenticate) {
        const auto name       = "hyprheic-appearance-" + std::to_string(getpid());
        const auto busAddress = "unix:abstract=" + name;
        require(setenv("DBUS_SESSION_BUS_ADDRESS", busAddress.c_str(), 1) == 0, "Cannot set test bus address");
        const ObjectPtr<GSocketAddress>  address{g_unix_socket_address_new_with_type(name.c_str(), name.size(), G_UNIX_SOCKET_ADDRESS_ABSTRACT), g_object_unref};
        const ObjectPtr<GSocketListener> listener{g_socket_listener_new(), g_object_unref};
        require(g_socket_listener_add_address(listener.get(), address.get(), G_SOCKET_TYPE_STREAM, G_SOCKET_PROTOCOL_DEFAULT, nullptr, nullptr, nullptr),
                "Cannot listen on fake D-Bus socket");

        const ObjectPtr<GCancellable> stop{g_cancellable_new(), g_object_unref};
        std::promise<bool>            authenticated;
        auto                          serverResult = authenticated.get_future();
        const std::jthread            server{[&](std::stop_token token) {
            std::latch               stopped{1};
            const std::stop_callback cancel{token, [&] {
                                                g_cancellable_cancel(stop.get());
                                                stopped.count_down();
                                            }};
            if (!authenticate)
                return; // A listening socket with no accept/authentication.
            const ObjectPtr<GSocketConnection> socket{g_socket_listener_accept(listener.get(), nullptr, stop.get(), nullptr), g_object_unref};
            constexpr auto FLAGS = static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_SERVER | G_DBUS_CONNECTION_FLAGS_DELAY_MESSAGE_PROCESSING);
            const std::unique_ptr<char, decltype(&g_free)> guid{g_dbus_generate_guid(), g_free};
            const ObjectPtr<GDBusConnection> connection{socket ? g_dbus_connection_new_sync(&socket->parent_instance, guid.get(), FLAGS, nullptr, stop.get(), nullptr) : nullptr,
                                                        g_object_unref};
            authenticated.set_value(connection != nullptr);
            if (connection)
                stopped.wait();
        }};
        const auto                    start = std::chrono::steady_clock::now();
        require(!Hyprheic::readDesktopAppearance(), "Stalled bus returned an appearance");
        requireTimeout(std::chrono::steady_clock::now() - start, authenticate ? "D-Bus Hello" : "D-Bus authentication");
        if (authenticate)
            require(serverResult.wait_for(0s) == std::future_status::ready && serverResult.get(), "Fake bus did not complete authentication");
    }
}

int main() {
    try {
        require(unsetenv("DBUS_SESSION_BUS_ADDRESS") == 0 && unsetenv("XDG_RUNTIME_DIR") == 0, "Cannot clear session bus environment");
        require(!Hyprheic::readDesktopAppearance(), "No session bus should not supply an appearance");
        testBusSetupTimeout(false);
        testBusSetupTimeout(true);
        require(unsetenv("DBUS_SESSION_BUS_ADDRESS") == 0, "Cannot clear test socket address");
        const ObjectPtr<GTestDBus> bus{g_test_dbus_new(G_TEST_DBUS_NONE), g_object_unref};
        g_test_dbus_up(bus.get());
        require(!Hyprheic::readDesktopAppearance(), "No portal should not supply an appearance");
        testPreference(bus.get(), "({'org.freedesktop.appearance': {'color-scheme': <uint32 1>}},)", eWallpaperAppearance::DARK, "Dark preference was not read");
        testPreference(bus.get(), "({'org.freedesktop.appearance': {'color-scheme': <uint32 2>}},)", eWallpaperAppearance::LIGHT, "Light preference was not read");
        testPreference(bus.get(), "({'org.freedesktop.appearance': {'color-scheme': <uint32 0>}},)", std::nullopt, "No preference returned an appearance");
        testPreference(bus.get(), "({'org.freedesktop.appearance': {'color-scheme': <uint32 3>}},)", std::nullopt, "Unknown preference returned an appearance");
        testPreference(bus.get(), "({'org.freedesktop.appearance': {'color-scheme': <int32 1>}},)", std::nullopt, "Signed preference returned an appearance");
        testPreference(bus.get(), "({'org.freedesktop.appearance': {'color-scheme': <<uint32 1>>}},)", std::nullopt, "Double-boxed preference returned an appearance");
        testPreference(bus.get(), "({'org.freedesktop.appearance': {'contrast': <uint32 1>}},)", std::nullopt, "Missing color-scheme returned an appearance");
        testPreference(bus.get(), "({'org.other.appearance': {'color-scheme': <uint32 1>}},)", std::nullopt, "Wrong namespace returned an appearance");
        testPreference(bus.get(), "(uint32 1,)", std::nullopt, "Malformed reply body returned an appearance");
        testPreference(bus.get(), nullptr, std::nullopt, "Unresponsive portal returned an appearance", eReplyMode::TIMEOUT);
        testPreference(bus.get(), nullptr, std::nullopt, "Disconnected bus returned an appearance", eReplyMode::DISCONNECT);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
