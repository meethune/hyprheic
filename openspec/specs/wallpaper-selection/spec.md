# Wallpaper Selection

## Purpose

Let a Hyprland user inspect a local HEIC, save it as the wallpaper choice for the captured output, and request that the plugin apply the saved choice. The inspection window reports the inspection, save, and application results as text only, without an image preview.

## Requirements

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

The command SHALL run `heic-inspect` on the chosen local path and display the full copyable text summary on success. The result window SHALL NOT render or preview image pixels; wallpaper rendering belongs to the plugin. Selection and inspection errors SHALL be reported. Failed inspection SHALL NOT change the saved or displayed wallpaper.

#### Scenario: Read a valid file
- **WHEN** `heic-inspect` succeeds for the selected file
- **THEN** the result window shows its text summary without displaying image pixels

#### Scenario: Reject a malformed file
- **WHEN** a selected file fails inspection even though it has a `.heic` extension
- **THEN** the result window shows the inspector's diagnostic and the saved and displayed wallpaper are unchanged

### Requirement: Persist a verified path per output

After successful inspection, the command SHALL atomically update the captured output's entry in `$XDG_CONFIG_HOME/hypr/hyprheic/selection.json`, defaulting to `~/.config/hypr/hyprheic/selection.json`. It SHALL store the absolute local `path` and `scale`, handle `frame` as specified below, preserve the configured `progress` and `fade` and other outputs' choices, and report whether and for which output it saved. A read or write failure SHALL NOT replace the previous config.

#### Scenario: Replace one of two selections
- **GIVEN** the selection file contains entries for `DP-1` and `DP-2`
- **WHEN** the user successfully selects a new image for `DP-2`
- **THEN** the config preserves the `DP-1` entry and stores the new absolute path for `DP-2`
- **AND** `DP-2` keeps its scale and progress modes and fade duration, omits `frame` if sequential, and resets to frame `0` otherwise
- **AND** the result confirms the save for `DP-2` without a second confirmation

#### Scenario: The existing config cannot be updated
- **WHEN** the inspection succeeds but the existing config is malformed or the destination cannot be written
- **THEN** the result shows the inspection summary and a save error, not a save confirmation
- **AND** the previous config remains unchanged and no application is requested

#### Scenario: Read existing path-only settings
- **WHEN** the plugin or selector reads an existing output entry that is an absolute path string
- **THEN** it treats the entry as that path with `scale` set to `zoom`, `progress` set to `static`, `frame` set to `0`, and fading disabled

#### Scenario: Select a path with or without existing settings
- **WHEN** the user successfully selects an image for an output with no entry
- **THEN** the saved entry uses `zoom`, `static`, frame `0`, and fading disabled
- **AND** a later successful selection of the same path preserves its configured scale, progress, frame, and fade

#### Scenario: Reselect an unseeded sequential path
- **GIVEN** an existing sequential selection has no `frame`
- **WHEN** the picker successfully saves that same path again
- **THEN** the entry still omits `frame` and remains eligible for an appearance-based start

### Requirement: Apply the saved selection to the captured output

After a successful save, the command SHALL request that the originating Hyprland instance apply the saved entry to the captured output. It SHALL distinguish saved from applied and SHALL NOT report application without confirmation. An unavailable, pending, failed, or superseded application SHALL NOT undo the save.

#### Scenario: Apply a newly saved selection
- **WHEN** the selector successfully saves and the plugin confirms application
- **THEN** the result reports both save and application, and the selected wallpaper has been adopted for drawing on the captured output
- **AND** any fade to the selected wallpaper need not be finished for application to be confirmed
- **AND** a later focus change does not redirect the request or change other outputs

#### Scenario: The wallpaper cannot be applied immediately
- **WHEN** the save succeeds but the plugin is unavailable, reports a failure, or does not confirm application before the helper's wait expires
- **THEN** the result reports the save and the distinct application status without claiming success or deleting the saved entry
