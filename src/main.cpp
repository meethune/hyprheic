#include <hyprland/src/plugins/PluginAPI.hpp>

#include <stdexcept>
#include <string_view>

APICALL EXPORT std::string PLUGIN_API_VERSION() {
    return HYPRLAND_API_VERSION;
}

APICALL EXPORT PLUGIN_DESCRIPTION_INFO PLUGIN_INIT(HANDLE) {
    if (std::string_view{__hyprland_api_get_hash()} != __hyprland_api_get_client_hash())
        throw std::runtime_error("hyprheic: Hyprland build mismatch; rebuild against the running compositor");

    return {
        "hyprheic",
        "Dynamic HEIF wallpaper plugin for Hyprland",
        "hyprheic contributors",
        HYPRHEIC_VERSION,
    };
}
