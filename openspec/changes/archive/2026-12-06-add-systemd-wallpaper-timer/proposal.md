# Proposal

## Why

`hyprheic` already chooses the correct `h24` still at startup or on reload, but nothing requests a refresh as the day progresses. Scheduling should be opt-in and should not reload other wallpaper modes or depend on which display has focus.

## What Changes

- Ship an opt-in systemd user timer and one-shot service that request a time-only refresh from the intended Hyprland instance. The build and packaging paths do not enable or start them.
- Use one refresh per session, with each connected independent `progress: "time"` output evaluated against its own saved HEIC timetable. Skip unchanged stills and leave other progression modes and saved settings untouched.
- Keep startup, picker, and manual reload behavior unchanged. Keep the existing renderer and fade path; do not add a compositor scheduler, standalone daemon, or new selection fields.

## Capabilities

### New Capabilities

- `wallpaper-scheduling`: Opt-in systemd user scheduling, explicit Hyprland instance targeting, and operator setup and verification.

### Modified Capabilities

- `wallpaper-rendering`: Extend `h24` selection to a time-only refresh that respects independent outputs and skips unchanged replacements without changing ordinary reload behavior.

## Impact

Adds a dedicated refresh request to the plugin and a systemd user service and timer. Updates packaging and setup documentation; the HEIC metadata format, wallpaper settings schema, and selector interface stay unchanged.
