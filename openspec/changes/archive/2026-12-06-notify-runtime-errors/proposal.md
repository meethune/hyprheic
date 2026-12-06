# Proposal

## Why

Wallpaper failures can leave the desktop looking unchanged, and a failed sequential cursor save can leave it looking correct until the next reload repeats the frame. Users should see actionable problems without having to watch Hyprland's log or poll a request token.

## What Changes

- Show a native Hyprland toast when a wallpaper load fails during startup or reload, including config read/validation failures, wallpaper read or decode failures, and failures to prepare a drawable texture.
- Show a warning if a wallpaper applied but the next sequential frame could not be saved.
- Identify the affected output for output-specific faults and state what happened to the wallpaper. Report a shared config failure once per reload rather than once per output, and retain technical details in the Hyprland log.
- Keep existing picker, command, and plugin initialization diagnostics. Do not toast for ordinary cancellation, supersession, output disconnect, or invalid command syntax.
- No integrity checks, frame skipping or retries, scheduling, or new config fields.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `wallpaper-rendering`: Notify users of actionable runtime failures in wallpaper loading, rendering, and sequential cursor persistence.

## Impact

The wallpaper loader and compositor integration will carry and present actionable diagnostics using the target Hyprland SDK's native notification API. Tests and user documentation will cover when notifications appear and what they mean. The picker, standalone inspector, config format, and reload/status protocol remain unchanged.
