# Proposal

## Why

The HEIC inspector can validate a file but does not give users a desktop workflow for choosing a wallpaper for a monitor. Record that choice now so a later rendering change can consume it without coupling file selection and inspection to the compositor.

## What Changes

- Document an opt-in `Super+Shift+B` binding in `hyprland.lua` that launches the one-shot `hyprheic-select` helper.
- Use the desktop file chooser to select one local HEIC, capture the focused monitor when the chooser returns, and display the `heic-inspect` text summary or an error.
- Save the absolute path for that monitor only after successful inspection, preserving existing choices for other monitors. Cancellation or failure leaves the prior selection intact.
- Make the helper and inspector available in the user-facing install. Do not change the compositor module, render a wallpaper, activate a service or timer, or edit the user's Lua configuration.

## Capabilities

### New Capabilities

- `wallpaper-selection`: Select and inspect a local HEIC from Hyprland and persist the verified path for the focused monitor.

### Modified Capabilities

None.

## Impact

Adds a companion helper and install targets alongside the existing plugin, and documents a Lua binding and a per-user selection file. The helper uses the freedesktop FileChooser portal, GTK 4 for the text result, and Hyprland IPC for the focused output. The existing inspector's behavior and the plugin's ABI and dependencies stay unchanged.
