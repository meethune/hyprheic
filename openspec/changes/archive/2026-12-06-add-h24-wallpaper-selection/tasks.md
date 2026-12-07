# Tasks

## 1. Metadata and inspection

- [x] 1.1 Establish the supported `h24` index-to-item ordering from the authoring convention and a synthetic multi-image fixture with a non-first primary. Record and verify the expected HEIF item IDs independently of `hyprheic`. Check parser SDK availability through the shared CMake and Nix paths before choosing dependencies; report missing prerequisites before changing the environment.
- [x] 1.2 Implement the shared bounded primary-XMP reader and interpreted `heic-inspect` summary. Add tests for the synthetic schedule's ordering and resolved item IDs, absent/unsupported metadata, and invalid payloads, times, and indices. Verify ordinary inspection still succeeds with unusable `h24` and neither output path dumps raw metadata. Document the schedule summary and use the local `Tech_Factory.heic` to verify the five mappings in the spec when available.

## 2. Time-based selection on load

- [x] 2.1 Accept per-output `progress: "time"` and select the scheduled item in the existing worker, reading the local clock on load. Verify exact boundaries, before-first wrap, startup and manual reload, unchanged saved config, and no changes to direct frame indices or other progression modes. Verify missing or unusable schedules preserve the previous wallpaper and surface a load failure. Document how to opt in and that this mode does not refresh on its own.

## 3. Integration verification

- [x] 3.1 Build with the selector against the exact target Hyprland SDK, run full CTest and the README's clang-tidy workflow, and check the Nix package path if dependencies changed. On `rednix`, compile only `hyprheic` unless the operator explicitly authorizes a specific dependency build.
- [x] 3.2 With approval, use an isolated target compositor to verify startup and manual reload pick the correct still through the existing rendering path and that a failed time-mode replacement retains the current wallpaper. Compare captured pixels with known references and read back unchanged settings. Clean up and verify the active desktop was not changed. Do not install or enable a timer.

The operator approved compiling libplist 2.8.1 on `rednix` for this run. The overlay preserved the Hyprland 0.57.2 SDK; all other dependencies were prebuilt. The Nix build passed all 49 tests, and the isolated compositor confirmed startup, manual reload, error retention, and byte-for-byte settings preservation with the new parser.
