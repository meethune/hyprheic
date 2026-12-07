# hyprheic

hyprheic lets you use HEIC files as wallpapers in Hyprland. Each monitor can have its own wallpaper, and the plugin restores your selections when it loads.

## Features

- Fill the screen or show the whole image with letterboxing.
- Crossfade when the wallpaper changes.
- Pick a still from a HEIC file, choose one at random, or cycle through them on reload.
- Follow an Apple `h24` time-of-day schedule, with an optional systemd user timer to refresh it.
- Choose a wallpaper with the optional `hyprheic-select` file picker.
- Inspect a HEIC file from the terminal with `heic-inspect`, even without Hyprland running.

## Install

Follow the [installation guide](docs/install.md) for `hyprpm`, Nix, or CMake.

## Set a wallpaper

Once the plugin is loaded, run `hyprheic-select` in your Hyprland session. If you didn't install the picker, [add a wallpaper to `selection.json`](docs/usage.md#configure-wallpapers) and run `hyprctl hyprheic reload`.

The [usage guide](docs/usage.md) has a sample configuration, a keybind for the picker, and instructions for scheduled wallpapers.

## Get help

See [troubleshooting](docs/usage.md#troubleshooting-and-limits). If you're filing a bug, include the output of `hyprctl version`. To report a vulnerability privately, see the [security policy](SECURITY.md).

## Contribute

- [Contributing guide](CONTRIBUTING.md) and [code of conduct](CODE_OF_CONDUCT.md)
- [Development guide](docs/development.md): builds, tests, and static analysis
- [Changelog](CHANGELOG.md) and [release checklist](docs/releasing.md)

## License

[BSD 3-Clause](LICENSE).
