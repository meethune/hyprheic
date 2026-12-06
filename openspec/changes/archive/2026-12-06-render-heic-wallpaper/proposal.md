# Proposal

## Why

The selector currently verifies and saves a HEIC path without changing the desktop. Apply that choice to the selected display immediately and restore it when the plugin loads, so the saved selection controls the wallpaper rather than just recording it.

## What Changes

- Render the selected HEIC item behind windows on the captured Hyprland output after a successful selection, and restore configured wallpapers at plugin startup.
- Extend each output's entry in `selection.json` to hold `path`, `scale`, and `frame`. Continue reading legacy path strings as `zoom` and frame `0`.
- Default to centered, aspect-preserving crop-to-fill (`zoom`); offer centered fit with black bars (`letterbox`). Frame `0` selects the primary image; other indices address distinct top-level still images.
- Keep the copyable text inspection result and report whether the choice was saved and whether the plugin applied it. Provide a manual reload command for config edits; no new UI controls, preview, scheduling, or timed playback.

## Capabilities

### New Capabilities

- `wallpaper-rendering`: Restore and apply configured HEIC backgrounds per output, with explicit scale and frame behavior and safe replacement on successful load.

### Modified Capabilities

- `wallpaper-selection`: Save structured per-output settings and request application on the originating Hyprland instance while keeping the result window text-only.
- `heic-decoding`: Allow decoding a single explicitly selected top-level still image while keeping primary-only inspection unchanged.

## Impact

The plugin adds a reload entry point and draws cached textures through the pinned Hyprland renderer. It uses the shared JSON-GLib config parser and reusable HEIC decoder on a background thread. Unloading waits for any active load to return. The module needs no runtime helper, scaling library, or GTK dependency. Legacy config remains readable by the new version; older selectors do not understand the new object entries.
