# Wallpaper Rendering Delta

## MODIFIED Requirements

### Requirement: Choose an h24 still on load

For `progress: time`, the plugin SHALL choose the `h24` entry at or immediately before the current local time of day when loading a wallpaper. Before the day's earliest entry, it SHALL use the latest entry from the previous day. The mode SHALL ignore and not rewrite the saved `frame`. The selected still SHALL follow the existing application and fade behavior. Time alone SHALL NOT trigger a reload inside the plugin; periodic refreshes require an external request.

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
- **WHEN** the clock crosses the next timetable boundary without a load or an external refresh request
- **THEN** the plugin keeps displaying the current wallpaper

## ADDED Requirements

### Requirement: Refresh time-driven outputs independently

The plugin SHALL provide a time-only refresh request that checks each enabled, independent output configured with `progress: time` against its own saved timetable. The request SHALL NOT depend on focus or modify saved settings. Outputs without a time selection SHALL NOT have their wallpaper reloaded or cleared by the request.

#### Scenario: Two outputs have different timetables
- **GIVEN** two independent outputs use different valid `h24` timetables
- **WHEN** a refresh runs after a boundary in only one timetable
- **THEN** that output adopts its new still using its configured scaling and fade, and the other stays on its current still

#### Scenario: A session has mixed progression modes
- **GIVEN** connected outputs have time, sequential, random, static, or no selection
- **WHEN** a time-only refresh runs
- **THEN** only time selections are evaluated for replacement
- **AND** the other wallpapers and the selection file, including any saved sequential index, remain unchanged

#### Scenario: A display is disconnected or mirrors another
- **WHEN** a time-only refresh runs with an output disconnected, disabled, or mirroring another
- **THEN** the refresh does not target that output independently
- **AND** when the output becomes independent and enabled again, its normal restore path uses its own saved selection

#### Scenario: One timetable fails while another is usable
- **GIVEN** one eligible output has an unusable timetable and another has a valid replacement due
- **WHEN** a time-only refresh runs
- **THEN** the failing output keeps its working wallpaper and the failure is reported
- **AND** the other output can still adopt its replacement

### Requirement: Leave an unchanged scheduled wallpaper in place

A time-only refresh SHALL leave an already adopted scheduled still in place when the effective wallpaper is unchanged. It SHALL NOT restart a fade or request a repaint for that unchanged result. This optimization SHALL NOT change manual reload behavior.

#### Scenario: Refresh again before a different still is due
- **GIVEN** an output has already adopted the still selected by its current timetable and the effective wallpaper has not changed
- **WHEN** the service requests another refresh, including during a fade to that still
- **THEN** the plugin does not replace the wallpaper or start another fade for that still

#### Scenario: Refresh selects a replacement
- **WHEN** a time-only refresh selects a different effective wallpaper or the output has no plugin wallpaper
- **THEN** it uses the existing application and fade behavior on that output
