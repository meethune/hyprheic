# Tasks

## 1. Configuration and selection

- [x] 1.1 Parse per-output `fade` and preserve it when the picker saves a selection. Add config tests for omitted fields, legacy entries, `0`, `5000`, invalid types and ranges, same-path and new-path saves, and preservation across sequential updates. Document the field, defaults, and editing in `README.md`.

## 2. Rendering and adoption

- [x] 2.1 Implement compositor-driven crossfades with per-output repaint and cleanup, using the same render path for files and frames. Add focused tests for opacity at the start, midpoint and completion, hard cuts, and independently scaled images with letterbox bars. Document when fades occur and when first loads or disabled fades cut directly.
- [x] 2.2 Integrate latest-only deferred adoption with existing request status, sequential saves, and output lifecycle. Add focused tests for supersession, another output continuing while one is fading, cursor timing, failed/removed replacements, and cleanup on disconnect and unload. Document that `applied` does not wait for the fade to finish and that a staged result can outlast the selector's wait.

## 3. Integration verification

- [x] 3.1 Build against the exact target Hyprland SDK with the selector enabled. Run full CTest and the README's clang-tidy workflow; address diagnostics under `AGENTS.md`. If using `rednix`, build only `hyprheic` with prebuilt dependencies; stop if a dependency would need to compile.
- [x] 3.2 With approval, verify real compositor behavior in an isolated target Hyprland session: capture old, blended, and final pixels for both file and frame changes, including letterbox, a disabled fade, and an unaffected second output. Exercise overlapping reloads and a failed replacement, checking the adopted result, status and saved sequential frame. Clean up and confirm the active desktop is unchanged.
