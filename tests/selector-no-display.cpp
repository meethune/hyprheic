#include <filesystem>
#include <fstream>
#include <gio/gio.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace Fs = std::filesystem;

static void require(bool condition, const char* diagnostic) {
    if (!condition)
        throw std::runtime_error(diagnostic);
}

static void openFile(GDBusConnection* connection, const char* sender, const char*, const char*, const char*, GVariant*, GDBusMethodInvocation* invocation, gpointer data) {
    constexpr auto  HANDLE = "/org/freedesktop/portal/desktop/request/test/accepted";
    const char*     uris[] = {static_cast<const char*>(data), nullptr};
    GVariantBuilder results;
    g_variant_builder_init(&results, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(&results, "{sv}", "uris", g_variant_new_strv(uris, -1));
    g_dbus_connection_emit_signal(connection, sender, HANDLE, "org.freedesktop.portal.Request", "Response", g_variant_new("(ua{sv})", 0u, &results), nullptr);
    g_dbus_method_invocation_return_value(invocation, g_variant_new("(o)", HANDLE));
}

int main(int argc, char** argv) {
    if (Fs::path(argv[0]).filename() == "hyprctl") {
        if (argc != 5 || std::string_view(argv[1]) != "-i" || std::string_view(argv[2]) != "test_1_1" || std::string_view(argv[3]) != "-j" ||
            std::string_view(argv[4]) != "monitors") {
            if (const auto* unexpected = g_getenv("HYPRHEIC_TEST_UNEXPECTED_COMMAND"))
                std::ofstream(unexpected) << "unexpected hyprctl call\n";
            return 2;
        }
        std::cout << R"([{"name":"Virtual-1","focused":true}])";
        return 0;
    }
    try {
        require(argc == 3, "Expected selector and HEIC fixture paths");
        g_autofree char* directory = g_dir_make_tmp("hyprheic-no-display-XXXXXX", nullptr);
        require(directory, "Could not create temporary config directory");
        struct SCleanup {
            Fs::path path;
            ~SCleanup() {
                std::error_code ignored;
                Fs::remove_all(path, ignored);
            }
        } cleanup{directory};
        Fs::create_symlink(Fs::absolute(argv[0]), cleanup.path / "hyprctl");
        g_autofree char* uri = g_filename_to_uri(Fs::absolute(argv[2]).c_str(), nullptr, nullptr);
        require(uri, "Could not form fixture URI");

        g_autoptr(GTestDBus) bus = g_test_dbus_new(G_TEST_DBUS_NONE);
        g_test_dbus_up(bus);
        constexpr auto FLAGS               = static_cast<GDBusConnectionFlags>(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION);
        g_autoptr(GDBusConnection) service = g_dbus_connection_new_for_address_sync(g_test_dbus_get_bus_address(bus), FLAGS, nullptr, nullptr, nullptr);
        require(service, "Could not connect to private bus");
        constexpr auto DESKTOP        = "/org/freedesktop/portal/desktop";
        constexpr auto INFO           = "<node><interface name='org.freedesktop.portal.FileChooser'><method name='OpenFile'>"
                                        "<arg type='s'/><arg type='s'/><arg type='a{sv}'/><arg type='o' direction='out'/>"
                                        "</method></interface></node>";
        g_autoptr(GDBusNodeInfo) node = g_dbus_node_info_new_for_xml(INFO, nullptr);
        require(node, "Invalid test portal interface");
        const GDBusInterfaceVTable table{openFile, nullptr, nullptr, {}};
        require(g_dbus_connection_register_object(service, DESKTOP, node->interfaces[0], &table, uri, nullptr, nullptr), "Could not register test portal");
        g_autoptr(GVariant) owner =
            g_dbus_connection_call_sync(service, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
                                        g_variant_new("(su)", "org.freedesktop.portal.Desktop", 0u), G_VARIANT_TYPE("(u)"), G_DBUS_CALL_FLAGS_NONE, -1, nullptr, nullptr);
        require(owner, "Could not own test portal name");

        g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDERR_PIPE);
        g_subprocess_launcher_setenv(launcher, "PATH", directory, TRUE);
        g_subprocess_launcher_setenv(launcher, "GDK_BACKEND", "wayland", TRUE);
        g_subprocess_launcher_setenv(launcher, "XDG_RUNTIME_DIR", directory, TRUE);
        g_subprocess_launcher_setenv(launcher, "WAYLAND_DISPLAY", "nonexistent-test-display", TRUE);
        g_subprocess_launcher_setenv(launcher, "XDG_CONFIG_HOME", directory, TRUE);
        g_subprocess_launcher_setenv(launcher, "HYPRLAND_INSTANCE_SIGNATURE", "test_1_1", TRUE);
        const auto unexpectedCommand = cleanup.path / "unexpected-command";
        g_subprocess_launcher_setenv(launcher, "HYPRHEIC_TEST_UNEXPECTED_COMMAND", unexpectedCommand.c_str(), TRUE);
        g_autoptr(GSubprocess) child = g_subprocess_launcher_spawn(launcher, nullptr, argv[1], nullptr);
        require(child, "Could not launch selector");

        struct SResult {
            bool  done       = false;
            bool  read       = false;
            char* diagnostic = nullptr;
            ~SResult() {
                g_free(diagnostic);
            }
        } result;
        g_subprocess_communicate_utf8_async(
            child, nullptr, nullptr,
            [](GObject* source, GAsyncResult* res, gpointer data) {
                auto& result = *static_cast<SResult*>(data);
                result.read  = g_subprocess_communicate_utf8_finish(G_SUBPROCESS(source), res, nullptr, &result.diagnostic, nullptr);
                result.done  = true;
            },
            &result);
        while (!result.done)
            g_main_context_iteration(nullptr, TRUE);
        require(result.read && result.diagnostic, "Could not read selector stderr");
        const std::string_view diagnostic{result.diagnostic};
        require(diagnostic.contains("Could not open a display"), "Selector did not report failure to open the display");
        require(diagnostic.contains("Could not save the selection for Virtual-1: The result window cannot be displayed."), "Selector did not reach the save guard");
        require(g_subprocess_get_if_exited(child) && g_subprocess_get_exit_status(child) == 1, "Expected the selector to report failure");
        require(!Fs::exists(cleanup.path / "hypr/hyprheic/selection.json"), "Selector saved a selection before discovering that the display was unavailable");
        require(!Fs::exists(unexpectedCommand), "Selector requested application even though the display guard prevented the save");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
