# Proposal

## Why

New wallpaper files and new frames currently replace the visible wallpaper in a hard cut. Let users opt into a smooth transition without making image loading block the compositor or adding an animation dependency.

## What Changes

- Add an optional per-output `fade` integer to `selection.json`, in milliseconds from `0` to `5000` inclusive. Omission or `0` retains the hard cut. Picking a file preserves the output's configured fade.
- Crossfade between successfully loaded wallpapers on the same output, whether the file or the selected HEIC frame changed. Blend the letterbox bars with their image and keep the last working wallpaper on failure.
- Finish an active fade before starting another on that output. Keep only the newest eligible pending replacement, not a queue of intermediate images. A staged replacement is not applied until it starts replacing the displayed wallpaper.
- Keep the command protocol, frame selection modes, and failure reporting. Do not add scheduling, picker controls, or dependencies.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `wallpaper-rendering`: Add per-output crossfades and define how they interact with reloads, failures, and sequential progress.
- `wallpaper-selection`: Preserve the fade setting when saving a selection and clarify what the existing application confirmation means during a fade.

## Impact

Affects selection config parsing and persistence, loader handoff and request tracking, and the compositor wallpaper render pass. The selector stays text-only. Existing configurations and disabled fades keep the current behavior.
