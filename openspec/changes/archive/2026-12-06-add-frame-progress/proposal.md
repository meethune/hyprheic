# Proposal

## Why

hyprheic can render different still images from one HEIC, but currently only loads the configured index. Add load-time frame selection so users can verify different frames from the same file without editing the index between loads.

## What Changes

- Add a per-output `progress` setting to `selection.json` with three modes: `static`, `random`, and `sequential`.
- Default to `static`: use the manually configured `frame` when valid, otherwise use frame `0`.
- In `random` mode, choose a random frame on each load without updating `frame`.
- In `sequential` mode, start at frame `0`, then save the next index in the existing `frame` field after each successful load. Wrap to `0` after the last frame and resume from the saved index on the next load.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `wallpaper-rendering`: Select frames on load according to `progress` and advance the saved `frame` only for successful sequential loads.
- `wallpaper-selection`: Read and preserve the per-output `progress` setting while keeping the existing frame reset for a newly selected path.

## Impact

Shared wallpaper config, frame selection in the wallpaper loader, selector config saves, the README, and tests. No additional state field or scheduling mechanism.
