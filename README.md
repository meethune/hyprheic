# hyprheic

hyprheic is a Hyprland plugin for dynamic HEIF wallpapers. The scaffold builds and has been verified to load and unload in a live Hyprland v0.57.2 session. Primary-image HEIC decoding is available through a standalone developer tool; the plugin does not yet decode or render wallpapers or switch them automatically.

## Dependencies

- [Hyprland](https://github.com/hyprwm/Hyprland), with development headers for the **exact build** of the running compositor. The initial target is [v0.57.2](https://github.com/hyprwm/Hyprland/tree/v0.57.2). The plugin checks the compositor build hash at load time; a matching release number alone is not enough. Use the same compiler and C++ standard library as the target compositor.
- [libheif](https://github.com/strukturag/libheif), with development headers and an HEVC decoder (such as libde265) for HEIC inputs.
- CMake 3.30+, `pkg-config`, Make or another supported CMake generator, and a C++26 compiler. The upstream v0.57.2 Nix build uses GCC 16.

On Kali, the packages to review are `hyprland`, `hyprland-dev`, and `libheif-dev`. The `hyprland` package includes `hyprpm`; its header build also requires `hyprwayland-scanner` and the Hyprland source-build prerequisites. Having the libheif runtime or `heif-dec` installed is not enough to compile the plugin.

## Develop locally

```sh
cmake -G 'Unix Makefiles' -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

CTest checks the plugin exports and exercises matching and mismatched ABI hashes without starting Hyprland. In a separate live smoke test on `rednix`, the Nix-built `hyprheic` v0.1.0 appeared in the plugin list after loading and disappeared after unloading. The existing plugin list was restored, and the compositor remained responsive.

To repeat the smoke test from a matching Hyprland session (use the package's `lib/libhyprheic.so` path for a Nix build):

```sh
hyprctl plugin load "$PWD/build/libhyprheic.so"
hyprctl plugin list
hyprctl plugin unload "$PWD/build/libhyprheic.so"
hyprctl plugin list
```

Use the [Hyprland development conventions](https://raw.githubusercontent.com/hyprwm/Hyprland/refs/heads/main/AGENTS.md). The vendored v0.57.2 `.clang-format` uses `PackArguments`, so it requires clang-format 23 or newer; older formatters, including the one pinned by Hyprland's v0.57.2 Nix formatter, cannot read it.

```sh
clang-format-23 --dry-run --Werror src/main.cpp
cmake -G 'Unix Makefiles' -S . -B build-clang -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=clang++-23 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
clang-tidy-23 -p build-clang --checks='clang-analyzer-*' --warnings-as-errors='*' src/main.cpp
```

Use the Clang compile database for analysis; the GCC build includes `-fno-gnu-unique`, which clang-tidy does not accept. Build the plugin you actually load with the toolchain used for your compositor.

## Inspect a HEIC file

With the default `BUILD_TESTING=ON` build above, run:

```sh
./build/heic-inspect images/Tech_Factory.heic
```

Substitute any local HEIC path. The tool decodes only the primary image to RGBA8 and prints its item ID, dimensions, row stride, source depth and alpha, color profiles, and metadata block types and sizes after closing the file. It does not print raw pixels or metadata, export an image, or need a running compositor. It is not installed with the plugin. The example file is local and optional; CTest uses the generated files in `tests/fixtures/`.

## Packaging

- **hyprpm (non-Nix):** `hyprpm.toml` uses the same CMake build with Unix Makefiles, so it requires `make`. Once the repository is committed and accessible to `hyprpm`, add it with `hyprpm add <repository-url>` and enable `hyprheic`. The compositor SDK and libheif development files must resolve through `pkg-config` in the build environment.
- **Nix:** The flake uses the Hyprland package and toolchain from its locked Nixpkgs, without the upstream Hyprland overlay. When consuming this flake from a NixOS flake that also uses Nixpkgs Hyprland, set `hyprheic.inputs.nixpkgs.follows = "nixpkgs"` to share the same input.

```sh
nix build --no-update-lock-file 'path:.#hyprheic'
nix develop --no-update-lock-file 'path:.'
```

On `rednix`, dry-run the package build first by adding `--dry-run` to the `nix build` command. Proceed only if the plan builds `hyprheic` alone and fetches any missing dependencies prebuilt. If the lock and host move out of sync, check that the selected Hyprland package matches the installed compositor before using the plugin.

The BSD 3-Clause [license](LICENSE) and build conventions follow [Hyprland](https://github.com/hyprwm/Hyprland) and [hyprland-plugins](https://github.com/hyprwm/hyprland-plugins).

## Wallpaper scheduling

Keep scheduling outside the compositor: a systemd **user** timer will trigger a one-shot service that selects the wallpaper for the current time and tells the running Hyprland instance to apply it. No standalone daemon. Ship the units once the plugin has a working command to apply a wallpaper; the build and packaging paths must not enable them automatically. Before implementing selection, decide how the first supported wallpaper format maps the time of day to a HEIF image item, and use representative fixtures to verify it.
