# hyprheic

hyprheic is a Hyprland plugin for per-output HEIC wallpapers. It restores saved wallpapers on load and offers an optional file picker, crossfades, and automatic refresh for embedded time-of-day schedules.

## Features

- Set a different HEIC wallpaper and scaling mode on each output.
- Select a fixed or random frame, cycle frames on each load, or follow an embedded Apple `h24` schedule.
- Choose a wallpaper with the optional file picker or edit the settings by hand. Inspect HEIC files from the command line with `heic-inspect`.
- Opt in to a systemd user timer to refresh time-based wallpapers.

## Installation

The initial target is Hyprland v0.57.2. Build the plugin against the **exact build** of your running compositor with a compatible toolchain. A matching release number alone is not enough.

See the [installation guide](docs/install.md) for dependencies, setup with **hyprpm**, **Nix**, or **CMake**, and optional tools and scheduler units.

## Quick start

Once the plugin is loaded, run `hyprheic-select` from your Hyprland session if you installed the picker. You can also configure wallpapers directly in `~/.config/hypr/hyprheic/selection.json` (or under `$XDG_CONFIG_HOME`) and apply your changes with `hyprctl hyprheic reload`.

See the [usage guide](docs/usage.md) for a configuration example, the picker keybind, frame modes, scheduling, and troubleshooting.

## Getting help

Check [troubleshooting](docs/usage.md#troubleshooting-and-limits) first. If the problem persists, use the GitHub bug report form and include the exact Hyprland build. For suspected vulnerabilities, follow the [private reporting policy](SECURITY.md).

## Contributing

- [Contributing guide](CONTRIBUTING.md) and [code of conduct](CODE_OF_CONDUCT.md)
- [Development guide](docs/development.md) for building, testing, and static analysis
- [Changelog](CHANGELOG.md) and [release checklist](docs/releasing.md)

## License

[BSD 3-Clause](LICENSE). The license and build conventions follow [Hyprland](https://github.com/hyprwm/Hyprland) and [hyprland-plugins](https://github.com/hyprwm/hyprland-plugins).
