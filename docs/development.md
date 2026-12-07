# Develop hyprheic

Run these commands from the repository root. Use the [native build dependencies](install.md#build-dependencies) or the Nix shell below. See [AGENTS.md](../AGENTS.md) for code conventions.

## Build and test

```sh
cmake -G 'Unix Makefiles' -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

Add `-DHYPRHEIC_BUILD_SELECTOR=ON` to the configure command to include the picker and its tests. CTest checks the plugin exports, ABI guard, decoder, wallpaper loading, geometry, and scheduler without starting Hyprland. Leave the user timer uninstalled and disabled during builds and tests.

Use generated or redistributable HEIC fixtures. If you add one, document how it was made in [the fixture README](../tests/fixtures/README.md).

For local Nix development, enter the shell based on the locked Hyprland toolchain:

```sh
nix develop --no-update-lock-file 'path:.'
```

If your builder requires prebuilt dependencies, add `--dry-run` to the [Nix build command](install.md#nix). Proceed only if the plan builds hyprheic and uses prebuilt dependencies, including the Hyprland SDK and the libplist override.

The [CI workflow](../.github/workflows/ci.yml) builds both Nix outputs, runs CTest, checks the `hyprpm.toml` build, and runs static analysis. See the [release checklist](releasing.md) for tagging and drafting a release.

## Live smoke test

Use a test Hyprland session that matches the SDK and doesn't already have hyprheic loaded. The example uses the native build; for Nix, substitute the path to the package's `lib/libhyprheic.so`.

```sh
hyprctl plugin list
hyprctl plugin load "$PWD/build/libhyprheic.so"
hyprctl plugin list
hyprctl plugin unload "$PWD/build/libhyprheic.so"
hyprctl plugin list
```

Check that hyprheic appears after load and disappears after unload, leaving the starting plugin list intact. Make sure Hyprland still responds. To check what appears on screen, use the test below.

### Check sequential rendering

Load the plugin. Set a test output's wallpaper to the absolute path of `tests/fixtures/primary.heic`, with `"progress": "sequential"` and `"frame": 0`. [Reload that output](usage.md#restore-or-reload-wallpapers) three times, waiting for `applied` and checking the screen after each reload. Expect white, black, then white, with saved `frame` values `1`, `0`, then `1`.

### Run the build-tree inspector

The default `BUILD_TESTING=ON` build includes `heic-inspect`:

```sh
./build/heic-inspect tests/fixtures/primary.heic
```

## Formatting

Use clang-format 23 or newer. Older versions don't understand `PackArguments` in the vendored Hyprland `.clang-format`.

```sh
clang-format-23 --dry-run --Werror src/main.cpp
```

## Static analysis

Run the full clang-tidy check for C++ changes and fix advisory warnings as well as errors. The native check uses LLVM 23 and needs GTK 4 development files because it includes the picker:

```sh
CLANG_CXX=clang++-23 CLANG_TIDY=clang-tidy-23 RUN_CLANG_TIDY=run-clang-tidy-23 \
  bash scripts/check-clang-tidy.sh build-clang
```

To reproduce the CI analysis with the pinned Nix shell:

```sh
nix develop --no-update-lock-file 'path:.#ci' --command bash scripts/check-clang-tidy.sh build-clang
```

To check one file after configuring the database, run `clang-tidy-23 -p build-clang src/main.cpp`. If you don't have GTK 4 development files, configure a separate Clang build with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DHYPRHEIC_BUILD_SELECTOR=OFF` for a partial check that omits the picker and its tests.

The script enables tests and the picker, verifies `.clang-tidy`, and analyzes every translation unit. The configuration follows [Hyprland's check policy](https://github.com/hyprwm/Hyprland/blob/87a4d945eefd0f74bb06a9d3a1fc05aa4cee8ee3/.clang-tidy), limits header diagnostics to this project, and keeps Clang Static Analyzer findings as errors. Use the Clang database for analysis only: clang-tidy doesn't accept GCC's `-fno-gnu-unique`. Build the module you plan to load with the compositor's toolchain.
