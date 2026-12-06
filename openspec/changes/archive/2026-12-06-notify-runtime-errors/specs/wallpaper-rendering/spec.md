# Spec Delta

## ADDED Requirements

### Requirement: Notify the user of actionable wallpaper runtime failures

During startup restoration or reload, the plugin SHALL request a native Hyprland notification for actionable failures to read settings, load or render a wallpaper, or save sequential progress. The notification SHALL identify the affected output when applicable and summarize the outcome. The plugin SHALL retain technical diagnostics in the compositor log and preserve existing request status behavior.

#### Scenario: The shared config cannot be loaded
- **WHEN** startup or a reload cannot read or validate the selection config
- **THEN** the plugin requests one notification for that request, even when multiple outputs are affected
- **AND** the notification identifies `selection.json` and says the backgrounds were unchanged

#### Scenario: A wallpaper cannot be applied
- **WHEN** an output's wallpaper cannot be read or decoded, or its texture cannot be prepared for drawing
- **THEN** the plugin requests one notification identifying that output and the cause of the failure
- **AND** the notification says the background was unchanged

#### Scenario: The wallpaper applied but sequential progress was not saved
- **WHEN** the plugin applies a wallpaper but fails to save the next sequential frame
- **THEN** the plugin requests one warning identifying that output and explaining that the wallpaper applied but the next frame could not be saved

#### Scenario: No actionable runtime failure occurred
- **WHEN** an operation succeeds, is cancelled or superseded, or is dropped because its output disconnected, or a command is rejected for invalid syntax
- **THEN** the plugin does not request a runtime failure notification for that outcome
