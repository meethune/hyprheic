# Changelog

## 0.1.0

First release of hyprheic, a Hyprland plugin for per-output HEIC wallpapers.

- Restore saved wallpapers on load and apply replacements per output. Choose zoom or letterbox scaling and optionally crossfade between wallpapers. A failed manual reload keeps the last working wallpaper and shows a Hyprland notification.
- Use a fixed frame, random or sequential frame selection, or an embedded Apple `h24` time-of-day schedule. Sequential mode can seed its first frame from desktop light/dark appearance when no cursor is saved.
- Use the optional `hyprheic-select` portal file picker to select a wallpaper for an output.
- Inspect HEIC image metadata with the standalone `heic-inspect` tool, even when Hyprland isn't running.
- Opt in to a systemd user timer to refresh time-based wallpapers for a selected Hyprland session. The timer is not enabled by default.

See [installation and compatibility](docs/install.md#compatibility).
