# Develop hyprheic

Follow the [project development conventions](../AGENTS.md) and build against the [exact target Hyprland SDK](install.md#compatibility). See [native build dependencies](install.md#build-dependencies) or use the locked Nix development shell. Run commands from the repository root.

## Build and test

```sh
cmake -G 'Unix Makefiles' -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

Set `-DHYPRHEIC_BUILD_SELECTOR=ON` when testing the picker. CTest covers the plugin exports, ABI guard, decoder, wallpaper loading, geometry, scheduler, and the selector when enabled. It runs without starting Hyprland. Tests use [generated fixtures](../tests/fixtures/README.md); document any new fixtures there. Do not install or enable the user timer during build or test.

For local Nix development, enter the shell based on the locked Hyprland toolchain:

```sh
nix develop --no-update-lock-file 'path:.'
```

On a builder restricted to prebuilt dependencies, dry-run the [package build](install.md#nix) first and stop if the plan compiles anything other than hyprheic. This includes the Hyprland SDK and any libplist override. Keep build-only validation separate from deployment.

The [CI workflow](../.github/workflows/ci.yml) builds both Nix outputs, runs CTest, checks the `hyprpm.toml` build, and runs static analysis. See the [release checklist](releasing.md) for tagging and drafting a release.

## Live smoke test

Run from a matching test Hyprland session. Use `build/libhyprheic.so` for the native build or the package's `lib/libhyprheic.so` for a Nix build. Check the starting plugin list; use a session where hyprheic is not already loaded.

```sh
hyprctl plugin list
hyprctl plugin load "$PWD/build/libhyprheic.so"
hyprctl plugin list
hyprctl plugin unload "$PWD/build/libhyprheic.so"
hyprctl plugin list
```

Confirm hyprheic appears after load, the original plugin list is restored after unload, and the compositor remains responsive. An earlier scaffold smoke test on a matching Hyprland build verified this sequence; that result does not cover rendering.

For a separate rendering check with the plugin loaded, point a test output at `tests/fixtures/primary.heic` using an absolute path, set `"progress": "sequential"` and `"frame": 0`, then [reload that output](usage.md#restore-or-reload-wallpapers) three times, waiting for `applied` each time. The image should be white, black, then white, with saved `frame` values `1`, `0`, then `1`.

The default `BUILD_TESTING=ON` build also produces a local inspector. For example:

```sh
./build/heic-inspect tests/fixtures/primary.heic
```

## Formatting

The vendored Hyprland v0.57.2 `.clang-format` uses `PackArguments`, which requires clang-format 23 or newer. The formatter pinned by Hyprland v0.57.2 cannot read that option.

```sh
clang-format-23 --dry-run --Werror src/main.cpp
```

## Static analysis

`.clang-tidy` follows [Hyprland's check and severity policy](https://github.com/hyprwm/Hyprland/blob/87a4d945eefd0f74bb06a9d3a1fc05aa4cee8ee3/.clang-tidy), with header diagnostics scoped to this project and the existing Clang Static Analyzer checks kept as errors. Run the full workflow using matching LLVM 23 tools and a separate Clang compilation database:

```sh
CLANG_CXX=clang++-23 CLANG_TIDY=clang-tidy-23 RUN_CLANG_TIDY=run-clang-tidy-23 \
  bash scripts/check-clang-tidy.sh build-clang
```

To reproduce the CI analysis with the pinned Nix shell:

```sh
nix develop --no-update-lock-file 'path:.#ci' --command bash scripts/check-clang-tidy.sh build-clang
```

The script configures the Clang database with `BUILD_TESTING=ON` and `HYPRHEIC_BUILD_SELECTOR=ON`, runs `clang-tidy --verify-config`, then analyzes every translation unit. GTK 4 development files are required for the full run. If you lack them and need a partial check, configure a separate Clang build with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DHYPRHEIC_BUILD_SELECTOR=OFF`; it omits the selector and its tests. To check a single file against the full database, use `clang-tidy-23 -p build-clang src/main.cpp` on a native installation of LLVM 23.

For C++ changes, run the full check without overrides and address every emitted diagnostic, including advisory warnings. A zero clang-tidy exit code alone is not enough if warnings are still reported. Use the Clang database only for analysis: the GCC build includes `-fno-gnu-unique`, which clang-tidy does not accept. Build the plugin you load with the toolchain used for the target compositor.
