# Spec Delta

## ADDED Requirements

### Requirement: Choose an h24 still on load

For `progress: time`, the plugin SHALL choose the `h24` entry at or immediately before the current local time of day when loading a wallpaper. Before the day's earliest entry, it SHALL use the latest entry from the previous day. The mode SHALL ignore and not rewrite the saved `frame`. The selected still SHALL follow the existing application and fade behavior. Time alone SHALL NOT trigger a reload.

#### Scenario: Restore or reload a scheduled wallpaper
- **GIVEN** an output uses `progress: time` and its file has a usable timetable
- **WHEN** the plugin restores the output or the user requests a reload
- **THEN** it displays the scheduled still for the local time at that load, including selecting the new entry at its exact boundary
- **AND** the selection file is unchanged

#### Scenario: Wrap before the earliest entry
- **GIVEN** a timetable with entries at `06:30` and `22:00`
- **WHEN** the plugin loads the wallpaper at `02:00` local time
- **THEN** it selects the still associated with `22:00`

#### Scenario: A time-driven replacement cannot be selected
- **GIVEN** an output uses `progress: time`
- **WHEN** its wallpaper has no supported `h24` timetable or the timetable is unusable
- **THEN** the load fails with a diagnostic, uses the existing runtime failure reporting, and keeps the last working background and saved settings unchanged

#### Scenario: A timetable boundary passes without a load
- **WHEN** the clock crosses the next timetable boundary without a wallpaper load
- **THEN** the plugin keeps displaying the current wallpaper

## MODIFIED Requirements

### Requirement: Display the configured still image

The plugin SHALL use the per-output `progress` setting to choose a frame on load. The supported modes SHALL be `static` (the default), `random`, `sequential`, and `time`. The `static`, `random`, and `sequential` modes SHALL use the decoder's existing top-level still image order. In `static` mode the plugin SHALL use the manually configured `frame` or fall back to frame `0` (the primary item) if the value is missing or invalid. Wallpaper loads in `static` mode SHALL NOT update the saved index.

#### Scenario: Restore a non-primary frame
- **GIVEN** `progress` is omitted or set to `static`
- **WHEN** startup reads `frame: 1` for a HEIC with a decodable secondary still image
- **THEN** the output displays that item and keeps displaying it until the wallpaper is changed
- **AND** the saved frame is not changed by the load

#### Scenario: Fall back to the primary frame in static mode
- **GIVEN** a wallpaper entry otherwise valid for `static` mode
- **WHEN** `frame` is missing, is not a nonnegative integer, or is outside the image's frame range
- **THEN** the plugin displays frame `0` without rewriting the saved index
