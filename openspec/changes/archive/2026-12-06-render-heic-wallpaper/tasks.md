# Tasks

## 1. Build preflight

- [x] 1.1 Check the exact Hyprland SDK, libheif, and JSON-GLib SDK availability for plugin-only and full builds. On `rednix`, verify the locked dry-run plan uses prebuilt dependencies and would compile only `hyprheic`. Report missing or incompatible dependencies before making any workaround, installing packages, or changing pins.

## 2. Shared settings and still-image decoding

- [x] 2.1 Share the selection reader and atomic writer across the plugin and selector. Test legacy strings, omitted defaults, invalid `scale` and `frame`, same-path preservation, changed-path frame reset, and untouched entries and files on write failure. Document `selection.json` and downgrade behavior.
- [x] 2.2 Add indexed top-level HEIC decoding without changing primary inspection. Test distinct synthetic items, primary-first ordering, invalid indices, tile assembly, and unchanged inspector output. Verify that plugin-only builds link the reusable decoder without building the optional inspector or selector.

## 3. Background rendering and application

- [x] 3.1 Implement centered zoom and letterbox using the pinned Hyprland background pass and cached textures. Cover fill, fit, clipping, and output geometry changes with geometry tests; verify color channels, layer order, and bars using asymmetric content on the target compositor.
- [x] 3.2 Implement async startup and per-output/all-output reload, publishing only the latest ready texture. Test failure retention, removal on valid all-output reload, stale results, and cleanup without publishing queued or ready results on unload. Document the manual reload command and verify it on the target compositor. Document that unload can wait for the active read or decode.
- [x] 3.3 Have the selector request application on the captured instance/output after save and report save and apply outcomes separately. Test confirmation, unavailable plugin, failure, supersession, timeout, and skipped application on failed inspection or save. Keep the inspection result text-only and document the resulting workflow.

## 4. Integration

- [x] 4.1 Run CTest and validate local module-only and locked `rednix` packages. Verify the `hyprpm` module output, GTK exclusion from the module, optional companion tools, and remote staging cleanup. Do not compile dependencies on `rednix`.
- [x] 4.2 With approval for live testing, use an isolated config and synthetic images on two outputs to verify immediate application after selection, startup restoration of each output's settings, `zoom` and `letterbox`, a non-primary frame, and retention after a failed replacement. Verify that cancel and invalid input leave the config and desktop unchanged, and that unloading restores the original background provider.

## Workflow follow-up

- During spec sync, update the existing `wallpaper-selection` purpose to describe saving and requesting application while keeping the inspection window text-only; it currently describes the previous save-only behavior.
