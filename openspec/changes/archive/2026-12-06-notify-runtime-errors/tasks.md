# Tasks

## 1. Runtime diagnostics and notifications

- [x] 1.1 Carry typed runtime diagnostics through the loader and apply callback without changing wallpaper retention, cursor persistence, or request status. Extend loader tests to cover malformed shared config, unreadable/undecodable wallpaper, apply failure, and cursor-save failure, and verify that supersession and normal output loss do not produce actionable alerts.
- [x] 1.2 Request a native Hyprland toast on the compositor thread for each actionable diagnostic, coalescing a shared config failure by reload identity. Add automated coverage for toast text/outcome and output attribution, one shared alert per reload, a fresh reload alerting again, and no alert for normal outcomes. Document in the README which failures produce toasts and where to find detailed logs.

## 2. Integration verification

- [x] 2.1 Build against the exact target Hyprland SDK with the selector enabled and run the full CTest suite. If using `rednix`, use prebuilt dependencies only; stop if any dependency would need to compile.
- [x] 2.2 With approval for a live test, use an isolated Hyprland session to verify a shared malformed-config toast across two outputs, an output-specific load/decode toast with unchanged wallpaper, and a cursor-save warning with the new wallpaper still visible. Check that a successful reload shows no failure toast and that the active desktop is unchanged after cleanup.
