# Proposal

## Why

`Tech_Factory.heic` contains an embedded `h24` schedule, but `hyprheic` currently only reports the raw XMP block's presence and cannot use the schedule. Reading and applying it on demand is the first step toward scheduled wallpapers without introducing a timer yet.

## What Changes

- Extend `heic-inspect` with a readable summary of the embedded `h24` schedule, in time order. Do not print the raw metadata. The picker continues to display the inspector's existing text output.
- Add an opt-in per-output `progress: "time"` mode. On startup and existing reloads, choose the still for the latest scheduled time at or before the current local clock time, wrapping to the last entry before the day's first entry. Do not read or rewrite `frame` as a cursor in this mode.
- Resolve the schedule's image indices to the actual HEIF items without changing existing public frame numbering. Apply the chosen image through the existing asynchronous load and fade path. In time mode, report an absent or unusable schedule as a load failure and retain the last working background.
- Keep automatic refresh, systemd units, solar and appearance selection, picker controls, and IPC changes out of scope. Existing modes and defaults are unchanged.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `heic-decoding`: Read the embedded `h24` schedule and show its interpreted entries in `heic-inspect`.
- `wallpaper-rendering`: Use the embedded time schedule on load for outputs explicitly configured with `progress: "time"`.

## Impact

Affects the HEIC metadata reader and inspector, selection config validation, and the wallpaper worker's choice of still image. The picker, renderer, and reload protocol keep their existing roles. Automated coverage will use a redistributable synthetic fixture; `Tech_Factory.heic` is a separate local compatibility sample, not a new repository fixture.
