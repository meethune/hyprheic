# Install hyprheic

[hyprpm](#hyprpm) installs the plugin. Use [Nix](#nix) or [CMake](#cmake) if you also want the file picker, inspector, or scheduler.

## Compatibility

CMake checks for Hyprland 0.57.2 or newer. We've tested 0.57.2. Build the plugin against the SDK and toolchain for the Hyprland build you run. If you get a `Hyprland build mismatch` error after an update, rebuild the plugin.

## Build dependencies

For `hyprpm` and CMake builds:

- Hyprland development package
- C++26 compiler and compatible C++ standard library
- CMake 3.30+, `pkg-config`, and `make`
- Development packages for libheif, libxml2 2.13+, libplist 2.8.1+, GLib (including GIO), and JSON-GLib 1.10+
- GTK 4 development package for the optional file picker

If you're building the Hyprland SDK itself, you'll also need `hyprwayland-scanner` and Hyprland's build dependencies.

At runtime, libheif needs an HEVC decoder such as libde265. The picker also needs a FileChooser portal backend and GTK 4; the plugin doesn't use GTK.

## hyprpm

Replace `REPOSITORY_URL` with the hyprheic repository URL. Run these commands in your Hyprland session:

```sh
hyprpm add REPOSITORY_URL
hyprpm enable hyprheic
hyprpm reload
```

See the [hyprpm guide](https://wiki.hypr.land/hyprland-plugins/using-plugins/#hyprpm) to load enabled plugins at login. Use [CMake](#cmake) if you want to install the tools or timer separately.

## Nix

From the source checkout, build the plugin:

```sh
nix build --no-update-lock-file 'path:.#hyprheic'
```

The plugin is at `result/lib/libhyprheic.so`. The package also ships the [scheduler units](#install-the-optional-scheduler).

To build the optional picker and inspector into `result-tools/bin/`:

```sh
nix build --no-update-lock-file 'path:.#hyprheic-tools' --out-link result-tools
```

The flake uses the Hyprland package from its locked Nixpkgs. If your NixOS configuration also uses Nixpkgs Hyprland, set `hyprheic.inputs.nixpkgs.follows = "nixpkgs"` to build against the same package. If the selected Nixpkgs has libplist older than 2.8.1, the flake overrides it for hyprheic only.

## CMake

From the source checkout:

```sh
cmake -G 'Unix Makefiles' -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$HOME/.local" -DBUILD_TESTING=OFF
cmake --build build
cmake --install build
```

For the picker and inspector, add `-DHYPRHEIC_BUILD_SELECTOR=ON` to the first command. For just the inspector, use `-DHYPRHEIC_BUILD_INSPECTOR=ON`. Add the install prefix's `bin/` to your session's `PATH` to run the tools by name.

## Load the plugin

If you installed via Nix or CMake, load the module in your Hyprland session. Substitute the path to your installed file:

```sh
hyprctl plugin load /absolute/path/to/libhyprheic.so
hyprctl plugin list
```

To load it at login, add `hl.plugin.load("/absolute/path/to/libhyprheic.so")` to `hyprland.lua`. Use a path that will still exist after you move or remove the source checkout. If you installed via `hyprpm`, use its startup configuration instead.

Once it loads, [set a wallpaper](usage.md#select-a-wallpaper).

## Install the optional scheduler

The scheduler doesn't need the picker. Neither of these install methods enables the timer:

- **CMake:** Configure with `-DHYPRHEIC_INSTALL_SCHEDULER=ON` and your final `CMAKE_INSTALL_PREFIX`. The service uses the installed helper's path. You'll need `hyprctl`, Bash, and GNU `timeout` and `sleep`. If the install directory isn't on systemd's user unit search path, set `HYPRHEIC_SYSTEMD_USER_DIR` to a directory listed by `systemd-analyze --user unit-paths`.
- **Nix:** The `hyprheic` package includes both units under `lib/systemd/user/`. Expose them through your system configuration or use `systemctl --user link` with stable paths to both files.

[Register your Hyprland session and try a refresh](usage.md#wallpaper-scheduling) before enabling the timer.
