# Spec Delta

## MODIFIED Requirements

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
