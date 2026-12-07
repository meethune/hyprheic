# hyprheic

hyprheic is a Hyprland plugin that renders HEIC wallpapers per output. It restores saved selections when loaded and applies new selections from its companion file picker. An optional systemd user timer refreshes displays that use an embedded time-of-day schedule.

## Dependencies

- [Hyprland](https://github.com/hyprwm/Hyprland), with development headers for the **exact build** of the running compositor. The initial target is [v0.57.2](https://github.com/hyprwm/Hyprland/tree/v0.57.2). The plugin checks the compositor build hash at load time; a matching release number alone is not enough. Use the same compiler and C++ standard library as the target compositor.
- [libheif](https://github.com/strukturag/libheif), with development headers and an HEVC decoder (such as libde265) for HEIC inputs.
- libxml2 2.13+, libplist 2.8.1+, and GLib development files to read embedded wallpaper metadata. The libplist minimum includes limits on nesting and reference expansion when parsing binary plists. The plugin uses GIO for its optional desktop appearance lookup.
- JSON-GLib 1.10+ development files for the shared per-output settings, plus CMake 3.30+, `pkg-config`, Make or another supported CMake generator, and a C++26 compiler. The upstream v0.57.2 Nix build uses GCC 16.

On Kali, the packages to review are `hyprland`, `hyprland-dev`, `libheif-dev`, `libxml2-dev`, `libplist-dev`, `libglib2.0-dev`, and `libjson-glib-dev`. The `hyprland` package includes `hyprpm`; its header build also requires `hyprwayland-scanner` and the Hyprland source-build prerequisites. Having the libheif runtime or `heif-dec` installed is not enough to compile the plugin.

The optional selector also requires the GTK 4 development package and a running desktop FileChooser portal. The compositor module does not link against GTK.

## Develop locally

```sh
cmake -G 'Unix Makefiles' -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

CTest checks the plugin exports, ABI guard, wallpaper loading, scaling geometry, and (when enabled) selector behavior without starting Hyprland. In an earlier live smoke test on `rednix`, the scaffold loaded and unloaded, the original plugin list was restored, and the compositor remained responsive.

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
```

### Static analysis

`.clang-tidy` follows [Hyprland's check and severity policy](https://github.com/hyprwm/Hyprland/blob/87a4d945eefd0f74bb06a9d3a1fc05aa4cee8ee3/.clang-tidy), with header diagnostics scoped to this project and the existing Clang Static Analyzer checks kept as errors. Run it separately from the build using matching LLVM 23 tools and a Clang compilation database:

```sh
cmake -G 'Unix Makefiles' -S . -B build-clang -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_COMPILER=clang++-23 -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DBUILD_TESTING=ON -DHYPRHEIC_BUILD_SELECTOR=ON
clang-tidy-23 -p build-clang --verify-config src/main.cpp
run-clang-tidy-23 -p build-clang -clang-tidy-binary clang-tidy-23
```

This covers the plugin, both companion tools, and the C++ tests. Set `HYPRHEIC_BUILD_SELECTOR=OFF` if you don't have the GTK 4 development files; that omits the selector and its tests. To check a single file, run `clang-tidy-23 -p build-clang src/main.cpp`.

For C++ changes, run the full check without overrides and address every diagnostic. An exit code of zero is not enough if clang-tidy still reports warnings.

Use the Clang database only for analysis: the GCC build includes `-fno-gnu-unique`, which clang-tidy does not accept. Build the plugin you actually load with the toolchain used for your compositor.

## Inspect a HEIC file

With the default `BUILD_TESTING=ON` build above, run:

```sh
./build/heic-inspect images/Tech_Factory.heic
```

Substitute any local HEIC path. The tool decodes only the primary image to RGBA8 and prints its item ID, dimensions, row stride, source depth and alpha, color profiles, and metadata block types and sizes after closing the file. It does not print raw pixels or metadata, export an image, or need a running compositor. The example file is local and optional; CTest uses the generated files in `tests/fixtures/`. To install the inspector without the selector, configure CMake with `-DHYPRHEIC_BUILD_INSPECTOR=ON`, even with `BUILD_TESTING=OFF`.

If the primary image has an Apple `h24` timetable, the summary shows the local times and corresponding HEIF item IDs in time order. Those IDs are not public `frame` indices. An unusable timetable is reported without failing inspection of an otherwise decodable image.

`h24` currently requires the order of the top-level stills in the HEIC item-info box to match ascending item-ID order. If those orders disagree, the inspector reports an ambiguous schedule instead of guessing. This does not change public frame numbering.

## Select a wallpaper

With `hyprheic-select` on the Hyprland session's `PATH`, add this opt-in bind to `hyprland.lua`:

```lua
hl.bind("SUPER + SHIFT + B", hl.dsp.exec_cmd("hyprheic-select"))
```

The helper uses the desktop's configured [FileChooser portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.FileChooser.html). A Hyprland portal without a native FileChooser needs a backend such as `xdg-desktop-portal-gtk`. The helper captures the output focused when the chooser returns, not when the keybind was pressed. On success it saves the selection and asks the originating Hyprland instance to apply it to that output. The result window keeps the copyable `heic-inspect` summary and reports save and application separately; it does not preview the image. If the plugin isn't loaded or application fails or remains pending, the saved entry is still available on the next load.

A successful inspection saves the absolute path in `$XDG_CONFIG_HOME/hypr/hyprheic/selection.json` (usually `~/.config/hypr/hyprheic/selection.json`). The file is keyed by Hyprland output name:

```json
{
  "DP-1": { "path": "/home/user/Pictures/Sky.heic", "scale": "zoom", "frame": 0 }
}
```

Edit `scale` (`zoom` or `letterbox`), `frame`, `progress`, and `fade` in the file; the chooser does not expose these options. `fade` is an integer from `0` to `5000` milliseconds. Omitted values and legacy path-only strings default to `zoom`, frame `0`, `static`, and no fade (`0`). Selecting a new path retains the output's `scale`, `progress`, and `fade`. The picker omits `frame` in sequential mode so the next load can use desktop appearance; in other modes it resets `frame` to `0`. Selecting the same path preserves its settings. Other outputs' choices are preserved. Cancellation or a failed save leaves the previous file unchanged. Before downgrading to a selector that only understands path strings, back up the current file and replace each settings object with its `path` value.

## Restore or reload wallpapers

On startup the plugin loads entries for connected outputs. `zoom` centers and crops to fill; `letterbox` centers the whole image with black bars. Frame `0` is the HEIC primary still image; subsequent frames follow the remaining top-level still image IDs in ascending order. After editing the file, reload one output or all connected outputs:

```sh
hyprctl hyprheic reload DP-1  # Or omit DP-1 to reload all outputs.
hyprctl hyprheic status "$request_id"  # Use the entire token after "queued ".
```

`reload` returns `queued <generation>:<sequence>`. Pass the entire token to `status`; it expires when the plugin unloads. `applied` means the plugin updated its texture and requested a repaint, not that a frame has already been presented. For a single-output request, the output name and exact applied path follow `applied` on separate lines. Other statuses include `pending`, `failed` (with a diagnostic), `superseded`, and `unknown`. For a custom output literally named `--`, run `hyprctl hyprheic 'reload --'` so `hyprctl` doesn't consume the name as an option separator.

`progress` controls frame selection on each load, not on each repaint:

- `static` uses the configured `frame`, falling back to `0` for a missing or invalid index. It does not update the config.
- `random` picks a random frame without updating the config. It can pick the same frame twice.
- `sequential` uses a saved `frame`, including `0`. If `frame` is omitted, it reads the desktop's light/dark preference from the Settings portal and uses the matching still from supported Apple `apr` or `h24.ap` metadata. Without an unambiguous match it starts at `0`. After applying a frame, it saves the next public index in `frame`, wrapping to `0` after the last frame. Failed or superseded loads do not advance it. The picker omits `frame` when changing to a different file in sequential mode. To reseed an existing selection, remove `frame` while no load or save is pending, then reload the output. Theme changes do not automatically reload or reseed a wallpaper.
- Set `"progress": "time"` to use the file's embedded `h24` timetable. On startup or reload, it picks the latest entry at or before the current local time, or the previous day's last entry if the first time has not arrived. It ignores `frame` and does not rewrite the settings. If the timetable is missing or unusable, the load fails and the last working wallpaper stays visible. Time passing does not trigger a reload.

`hyprctl hyprheic refresh` checks only connected, independent `time` outputs. It skips unchanged stills without replacing their textures or restarting a fade, and leaves other modes and saved selections alone. Like `reload`, it returns a queue token for `hyprheic status`, or `busy` if a previous refresh is still pending. `refreshed` means the check finished without errors, including when no replacement was needed; it does not mean a new frame has been presented. If an output fails, the status reports the failure even if another output updated successfully.

A positive `fade` blends an already displayed wallpaper into a new file or frame on that output. Each wallpaper keeps its scaling, and letterbox bars fade with the image. An output's first wallpaper, or a replacement with `fade: 0`, appears without a fade.

If another replacement is ready while a fade is running, only the latest pending replacement can apply after the current fade. It stays `pending` until adopted, which can outlast the chooser's wait. `applied` and sequential frame saves do not wait for that replacement's own fade to finish.

Edit `selection.json` between loads. Wait for pending reloads or startup restoration to finish before saving a manual edit; a text editor does not take the lock shared by the plugin and picker, so a concurrent save may be overwritten.

To check the loop, point a test output at `tests/fixtures/primary.heic` using an absolute path, set `"progress": "sequential"` and `"frame": 0`, then reload that output three times, waiting for `applied` each time. The image should be white, black, then white, with saved `frame` values `1`, `0`, then `1`.

Wallpaper decoding limits each image to 33,554,432 pixels (128 MiB for the packed RGBA upload buffer, not a cap on total decoder memory). Failed replacements keep the last working wallpaper. An all-output reload restores the normal background for removed entries; unloading the plugin removes its drawing without reconfiguring the existing wallpaper provider.

At startup and on reload, a native Hyprland toast reports unreadable or invalid settings, a wallpaper load or render failure, or a failure to save the next sequential frame after applying the wallpaper. A shared settings failure shows one toast per reload; output-specific failures name the output. For details, run `hyprctl rollinglog -f` and look for `hyprheic:`. A cursor-save warning does not undo the wallpaper or change the request's `applied` status.

File I/O and decoding run on a background thread during normal use. Unloading discards unapplied updates but waits for an active load or a config write for an already applied frame. A slow or stuck operation can delay Hyprland during unload or shutdown. For a manual unload, let any pending reload finish first.

Hyprland's `render:xp_mode` skips the wallpaper pass on normal workspaces. Leave it disabled to see the wallpaper there; `applied` can still be reported when the texture was accepted but that pass is skipped. An output mirroring another display shares the source's wallpaper; when it becomes independent again, the plugin reads its saved entry afresh.

## Packaging

- **hyprpm (non-Nix):** `hyprpm.toml` uses the same CMake build with Unix Makefiles, so it requires `make`. Once the repository is committed and accessible to `hyprpm`, add it with `hyprpm add <repository-url>` and enable `hyprheic`. The development dependencies listed above must resolve through `pkg-config` in the build environment. This installs the module only. For the companion tools, configure the shared CMake build with `-DHYPRHEIC_BUILD_SELECTOR=ON`, build, and run `cmake --install` with your chosen prefix. Both executables go into that prefix's `bin/`.
- **Nix:** The flake uses the Hyprland package and toolchain from its locked Nixpkgs, without the upstream Hyprland overlay. When consuming this flake from a NixOS flake that also uses Nixpkgs Hyprland, set `hyprheic.inputs.nixpkgs.follows = "nixpkgs"` to share the same input.

```sh
nix build --no-update-lock-file 'path:.#hyprheic'
nix build --no-update-lock-file 'path:.#hyprheic-tools'
nix develop --no-update-lock-file 'path:.'
```

On `rednix`, dry-run the package build first by adding `--dry-run` to the `nix build` command. Proceed only if the plan builds `hyprheic` alone and fetches any missing dependencies prebuilt. If the lock and host move out of sync, check that the selected Hyprland package matches the installed compositor before using the plugin.

When the pinned Nixpkgs provides libplist older than 2.8.1, the flake overlays libplist 2.8.1 for `hyprheic` only, leaving the Hyprland SDK unchanged. If that library is not available prebuilt on `rednix`, stop unless the operator explicitly approves building it there.

The BSD 3-Clause [license](LICENSE) and build conventions follow [Hyprland](https://github.com/hyprwm/Hyprland) and [hyprland-plugins](https://github.com/hyprwm/hyprland-plugins).

## Wallpaper scheduling

The optional systemd **user** timer runs a one-shot once a minute. It targets one explicitly selected Hyprland session, then lets the plugin resolve each connected `time` output's own `h24` timetable. Missed transitions are not replayed; the next check uses the current local time. The timer does not start a daemon or enable itself.

For CMake, configure with `-DHYPRHEIC_INSTALL_SCHEDULER=ON` and the final `CMAKE_INSTALL_PREFIX` (the service embeds the helper's installed path). The option requires `hyprctl`, Bash, and GNU `timeout` and `sleep`. Install into a systemd user unit search path or set `HYPRHEIC_SYSTEMD_USER_DIR` to one; `systemd-analyze --user unit-paths` lists the paths. `hyprpm` does not install these units. For Nix, the `hyprheic` package ships both units under `lib/systemd/user/`; expose those files to the user manager through your configuration, or link both files from a stable installed package path with `systemctl --user link`. Neither option needs the selector.

In a terminal **inside the intended Hyprland session**, with `hyprheic` already loaded and at least one `progress: "time"` selection, register that session and run the one-shot before enabling the timer:

```sh
test -n "${HYPRLAND_INSTANCE_SIGNATURE:-}" &&
  systemctl --user set-environment "HYPRHEIC_INSTANCE_SIGNATURE=$HYPRLAND_INSTANCE_SIGNATURE"
systemctl --user daemon-reload
systemctl --user start hyprheic-refresh.service
journalctl --user -u hyprheic-refresh.service -n 20 --no-pager
```

Look for `scheduled refresh completed` and check the affected wallpaper. Completion includes an unchanged check and does not confirm pixels were presented. The service does not fall back when the selected session ends. Register again after a compositor restart; if automating registration at login, do it only in the intended desktop, not a nested instance. The user manager holds one target per user.

After verifying the one-shot, opt in with `systemctl --user enable --now hyprheic-refresh.timer`. Check the next trigger with `systemctl --user list-timers hyprheic-refresh.timer`. To stop scheduling, use `systemctl --user disable --now hyprheic-refresh.timer` and optionally clear the saved session target using `systemctl --user unset-environment HYPRHEIC_INSTANCE_SIGNATURE`.
