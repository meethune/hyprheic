# Changelog

## Unreleased (planned v0.1.0)

First release of hyprheic, a Hyprland plugin for per-output HEIC wallpapers.

- Restore saved wallpapers on load and apply replacements per output. Choose zoom or letterbox scaling and optionally crossfade between wallpapers.
- Use a fixed frame, random or sequential frame selection, or an embedded Apple `h24` time-of-day schedule. Sequential mode can seed its first frame from desktop light/dark appearance when no cursor is saved.
- Use the optional portal file picker to select a wallpaper, or the standalone `heic-inspect` tool to inspect image metadata without a running compositor.
- Opt in to a systemd user timer to refresh time-based wallpapers for a selected Hyprland session. The timer is not enabled by default.

The initial target is Hyprland v0.57.2. Build the module against the **exact** target compositor build and a compatible toolchain; a matching release number alone is not enough. See the [installation guide](docs/install.md).
