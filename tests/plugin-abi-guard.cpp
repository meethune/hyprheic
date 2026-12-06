#include <hyprland/src/plugins/PluginAPI.hpp>

#include <dlfcn.h>
#include <cstdio>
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

static const char*         hostHash = nullptr;

APICALL EXPORT const char* __hyprland_api_get_hash() {
    return hostHash;
}

int main(int argc, char** argv) {
    if (argc != 2 || (std::string_view{argv[1]} != "match" && std::string_view{argv[1]} != "mismatch")) {
        std::println(stderr, "Usage: {} <match|mismatch>", argv[0]);
        return 1;
    }

    const bool expectMatch = std::string_view{argv[1]} == "match";
    hostHash               = expectMatch ? __hyprland_api_get_client_hash() : "mismatched-test-abi";

    const std::unique_ptr<void, decltype([](void* handle) { dlclose(handle); })> plugin{dlopen(HYPRHEIC_TEST_PLUGIN_PATH, RTLD_NOW | RTLD_LOCAL)};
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
        if (info.name == "hyprheic")
            return 0;
        std::println(stderr, "Unexpected plugin name: {}", info.name);
    } catch (const std::runtime_error& error) {
        if (!expectMatch && std::string_view{error.what()}.contains("rebuild against the running compositor"))
            return 0;
        std::println(stderr, "Unexpected initialization error: {}", error.what());
    } catch (const std::exception& error) { std::println(stderr, "Unexpected exception from initialization: {}", error.what()); }
    return 1;
}
