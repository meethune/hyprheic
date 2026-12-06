# Wallpaper Selection

## Purpose

Let a Hyprland user inspect a local HEIC and record it as the wallpaper choice for a monitor without rendering it.

## ADDED Requirements

### Requirement: Open the desktop file chooser from Hyprland

The project SHALL provide a one-shot `hyprheic-select` command and document an opt-in `Super+Shift+B` binding in `hyprland.lua`. The command SHALL ask the configured desktop FileChooser portal for one local HEIC file. Cancelling the chooser SHALL exit without inspecting a file or changing saved selections.

#### Scenario: Open and cancel the chooser
- **WHEN** the user presses `Super+Shift+B` with the documented binding enabled and then cancels the chooser
- **THEN** the desktop's configured chooser closes without an inspection result or a config change

### Requirement: Use the focused output at selection time

On an accepted selection, the command SHALL capture the focused output's name from the Hyprland instance that launched it before inspecting the image. If the instance or a unique focused output cannot be determined, it SHALL report an error and SHALL NOT save a selection.

#### Scenario: Focus changes while the chooser is open
- **GIVEN** the chooser was opened while output `DP-1` was focused
- **WHEN** `DP-2` is focused when the chooser returns the selected file
- **THEN** the selection targets `DP-2`, even if focus changes again during inspection

#### Scenario: No focused output is available
- **WHEN** the chooser accepts a file but the originating instance does not report a focused output
- **THEN** the command reports the monitor lookup failure and leaves saved selections unchanged

### Requirement: Show the HEIC inspection result without rendering

The command SHALL run `heic-inspect` on the chosen local path and display the full copyable text summary on success. It SHALL report selection or inspection errors and SHALL NOT render, apply, or preview the wallpaper. A failed inspection SHALL NOT change saved selections.

#### Scenario: Read a valid file
- **WHEN** `heic-inspect` succeeds for the selected file
- **THEN** the result window shows its text summary without displaying image pixels

#### Scenario: Reject a malformed file
- **WHEN** a selected file fails inspection even though it has a `.heic` extension
- **THEN** the result window shows the inspector's diagnostic and the saved selection is unchanged

### Requirement: Persist a verified path per output

After successful inspection, the command SHALL atomically update the selected output's entry in `$XDG_CONFIG_HOME/hypr/hyprheic/selection.json`, defaulting to `~/.config/hypr/hyprheic/selection.json`. It SHALL store the absolute local path, preserve other outputs' choices, and report whether and for which output it saved. A read or write failure SHALL NOT replace the previous config.

#### Scenario: Replace one of two selections
- **GIVEN** the selection file contains entries for `DP-1` and `DP-2`
- **WHEN** the user successfully selects a new image for `DP-2`
- **THEN** the config contains the original `DP-1` path and the new absolute path for `DP-2`
- **AND** the result confirms the save for `DP-2` without a second confirmation

#### Scenario: The existing config cannot be updated
- **WHEN** the inspection succeeds but the existing config is malformed or the destination cannot be written
- **THEN** the result shows the inspection summary and a save error, not a save confirmation
- **AND** the previous config remains unchanged
