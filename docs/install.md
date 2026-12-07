# Install hyprheic

Choose [hyprpm](#hyprpm) for a module-only install outside NixOS, [Nix](#nix) for the locked packages, or [CMake](#cmake) to install from a source checkout with the options you need. Then see [usage](usage.md) to select a wallpaper or configure one by hand.

## Compatibility

The initial target is [Hyprland v0.57.2](https://github.com/hyprwm/Hyprland/tree/v0.57.2). Build against the development headers for the **exact build** of your running compositor. The plugin checks the compositor build hash at load time; matching release numbers are not enough. Use the same compiler and C++ standard library as the target compositor. The upstream v0.57.2 Nix build uses GCC 16.

## Build dependencies

For hyprpm and native CMake builds, install:

- The matching Hyprland SDK, a C++26 compiler, CMake 3.30+, `pkg-config`, and a CMake build tool. The examples and `hyprpm.toml` use Unix Makefiles, which requires `make`.
- [libheif](https://github.com/strukturag/libheif) development files and an HEVC decoder such as libde265. Having only the runtime or `heif-dec` is not enough to compile the plugin.
- libxml2 2.13+, libplist 2.8.1+, GLib (including GIO), and JSON-GLib 1.10+ development files. The libplist minimum includes limits on nesting and reference expansion when parsing binary plists.
- GTK 4 development files only if building the optional selector. The selector needs a working FileChooser portal at runtime; the compositor module does not link against GTK.

On Kali, review `hyprland`, `hyprland-dev`, `libheif-dev`, `libxml2-dev`, `libplist-dev`, `libglib2.0-dev`, and `libjson-glib-dev`. The `hyprland` package includes `hyprpm`; building the Hyprland headers also requires `hyprwayland-scanner` and the Hyprland source-build prerequisites.

## hyprpm

From the target Hyprland session, replace `REPOSITORY_URL` with the hyprheic repository URL. See [Hyprland's plugin manager guide](https://wiki.hypr.land/hyprland-plugins/using-plugins/#hyprpm) for `hyprpm` prerequisites and startup configuration.

```sh
hyprpm add REPOSITORY_URL
hyprpm enable hyprheic
hyprpm reload
```

`hyprpm` uses the shared CMake build and the declared dependencies must resolve through `pkg-config` in its build environment. It installs the plugin only. For the picker, inspector, or optional timer, use [CMake](#cmake).

## Nix

From the source checkout:

```sh
nix build --no-update-lock-file 'path:.#hyprheic'
nix build --no-update-lock-file 'path:.#hyprheic-tools' --out-link result-tools
```

`result/lib/libhyprheic.so` is the plugin. `result-tools/bin/` contains `hyprheic-select` and `heic-inspect`. The plugin output also ships the [scheduler units](#install-the-optional-scheduler); building the package does not enable them.

The flake uses the Hyprland package and toolchain from its locked Nixpkgs, without the upstream Hyprland overlay. When consuming it from a NixOS flake that also uses Nixpkgs Hyprland, set `hyprheic.inputs.nixpkgs.follows = "nixpkgs"` to share that input. Check that the resulting Hyprland package matches the running compositor before loading the module. If the selected Nixpkgs provides libplist older than 2.8.1, the flake overrides libplist for hyprheic only; it does not change the Hyprland SDK.

## CMake

From the source checkout, choose an install prefix and configure, build, and install:

```sh
cmake -G 'Unix Makefiles' -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DBUILD_TESTING=OFF
cmake --build build
cmake --install build
```

For the companion tools, add `-DHYPRHEIC_BUILD_SELECTOR=ON` to the configure command. It installs `hyprheic-select` and `heic-inspect` into the prefix's `bin/`. To install just the inspector alongside the plugin, use `-DHYPRHEIC_BUILD_INSPECTOR=ON` instead. Put the installed `bin/` on your session's `PATH` to run the tools by name.

## Load the plugin

For a manual CMake or Nix install, run this from the matching Hyprland session, substituting the absolute path to the installed module:

```sh
hyprctl plugin load /absolute/path/to/libhyprheic.so
hyprctl plugin list
```

To load a manually installed module at startup, add `hl.plugin.load("/absolute/path/to/libhyprheic.so")` to `hyprland.lua` using a stable path. If you installed with `hyprpm`, use its startup configuration instead. On load, hyprheic restores saved wallpapers for connected outputs. See [wallpaper setup](usage.md#select-a-wallpaper) to create a selection.

## Install the optional scheduler

Skip this if you do not use time-based wallpapers. Neither installation route enables the timer:

- **CMake:** Add `-DHYPRHEIC_INSTALL_SCHEDULER=ON` at configure time with the **final** `CMAKE_INSTALL_PREFIX`; the service embeds the installed helper path. This option needs `hyprctl`, Bash, and GNU `timeout` and `sleep`. Install the units into a systemd user unit search path, or set `HYPRHEIC_SYSTEMD_USER_DIR` to one. Run `systemd-analyze --user unit-paths` to list them.
- **Nix:** In the `hyprheic` output, both units are accessible under `lib/systemd/user/`. Expose them to the user manager through your configuration or link both files from a stable installed package path with `systemctl --user link`.

The scheduler does not need the selector. Once the units are available, follow [wallpaper scheduling](usage.md#wallpaper-scheduling) to register your session, test the one-shot, and opt in to the timer.
