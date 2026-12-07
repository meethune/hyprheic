# Wallpaper Rendering

## Purpose

Render a configured HEIC still image as each Hyprland output's desktop background and restore saved choices when the plugin loads.

## Requirements

### Requirement: Restore and reload wallpapers per output

The plugin SHALL load saved wallpaper settings for connected outputs at startup without blocking the compositor on file I/O or decoding. It SHALL provide a documented manual reload for one or all outputs. Outputs with no selection SHALL keep their normal background; a valid all-output reload SHALL restore the normal background on outputs whose entries were removed.

#### Scenario: Restore two saved selections
- **GIVEN** two connected outputs have distinct valid entries and another has no entry
- **WHEN** the plugin starts
- **THEN** each configured output shows its own saved path and scale with the frame chosen by its `progress` mode
- **AND** the unconfigured output keeps its normal background

#### Scenario: Reload manual config edits
- **WHEN** the user edits `scale`, `frame`, `progress`, or `fade` and reloads that output
- **THEN** the plugin applies that output's edited settings without changing other outputs

#### Scenario: Remove a configured background
- **WHEN** the user removes an output's entry from a valid config and reloads all outputs
- **THEN** that output returns to its normal background without stopping or reconfiguring any other wallpaper provider

### Requirement: Scale the wallpaper without distorting it

The plugin SHALL preserve the decoded item's aspect ratio and center it on the target output. `zoom` SHALL fill the output and crop overflow; `letterbox` SHALL fit the whole image and fill unused areas with black. An omitted `scale` SHALL use `zoom`.

#### Scenario: Fill a wide output with a narrower image
- **GIVEN** a narrower image is selected for a wider output with `scale` omitted
- **WHEN** the image is rendered
- **THEN** it covers the output, with equal overflow cropped from the top and bottom and no bars

#### Scenario: Fit a narrower image on a wide output
- **WHEN** the same image is rendered with `scale` set to `letterbox`
- **THEN** all of it is visible, with equal black bars on the left and right

#### Scenario: Output geometry changes
- **WHEN** the output size, scale factor, or rotation changes
- **THEN** the wallpaper remains centered and follows its configured scaling mode on that output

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

### Requirement: Keep the last working background on load failure

The plugin SHALL adopt a replacement only after it is ready to draw. Failed or superseded loads SHALL NOT replace the current background or modify saved choices. The plugin SHALL report failures and SHALL remove its own drawing on unload without changing saved choices.

#### Scenario: A requested replacement fails
- **GIVEN** an output displays a working wallpaper
- **WHEN** the replacement cannot be read, has an invalid scale, or the chosen image cannot be decoded or uploaded
- **THEN** the current wallpaper remains visible and the failure is reported

#### Scenario: A newer load overtakes an older one
- **WHEN** two reloads target the same output and the older one finishes last
- **THEN** the older result is not applied over the newer request

#### Scenario: Unload during a load
- **WHEN** the plugin is unloaded while a wallpaper update is queued or in progress
- **THEN** queued and unpublished updates are discarded, and the normal background is restored when unload completes
- **AND** an active read or decode can delay unload; its result is not applied during teardown
- **AND** the saved config remains unchanged

### Requirement: Choose a random still image on load

For `progress: random`, the plugin SHALL choose a random frame on each wallpaper load independently of the saved `frame`. The load SHALL NOT update the saved index.

#### Scenario: Load a random frame from a two-frame image
- **GIVEN** a HEIC with two decodable frames and `progress: random`
- **WHEN** the wallpaper is loaded
- **THEN** the plugin selects and displays one of the two frames without updating `frame`

### Requirement: Persist sequential frame progression on load

For `progress: sequential`, the plugin SHALL use the saved `frame` when present. If omitted, it SHALL use the embedded still matching the desktop appearance preference, or frame `0` if no usable match exists. After applying the chosen frame, it SHALL save the next public index in that output's `frame`, wrapping to `0` after the last index. Failed or superseded loads SHALL NOT advance the index.

#### Scenario: Display both frames and wrap to the first
- **GIVEN** a two-frame HEIC configured with `progress: sequential` and either no saved index and no usable appearance match, or an explicit `frame: 0`
- **WHEN** three loads complete successfully
- **THEN** the output displays frames `0`, `1`, and `0` in that order
- **AND** the saved `frame` after each load is `1`, `0`, and `1`, respectively

#### Scenario: Resume using the saved index
- **GIVEN** a successful sequential load saved `frame: 1`
- **WHEN** the plugin is unloaded and loaded again with the same selection file
- **THEN** it displays frame `1` before updating the saved index

#### Scenario: Seed a new sequence from desktop appearance
- **GIVEN** a sequential selection omits `frame` and its HEIC has a usable mapping for the desktop appearance
- **WHEN** startup or reload loads the selection
- **THEN** the output displays the still matching that preference
- **AND** adoption saves the next public frame index, not the authored index or the starting frame

#### Scenario: Keep the numeric fallback
- **WHEN** a sequential load has a present invalid cursor, or lacks a cursor and the portal is unavailable, has no recognized preference, or has no usable matching still in the metadata
- **THEN** it starts at public frame `0` and proceeds in the existing numeric order

#### Scenario: Leave a running sequence alone when appearance changes
- **GIVEN** a sequential selection has a valid saved cursor, including an explicit or wrapped `0`
- **WHEN** the desktop appearance changes
- **THEN** that change alone does not reload the wallpaper
- **AND** the next load uses the saved cursor instead of reseeding

#### Scenario: The appearance-selected still fails to load
- **WHEN** a mapped starting still cannot be decoded or applied, or its load is superseded
- **THEN** the plugin keeps the working wallpaper and does not save a cursor for that load
- **AND** an actual load or apply failure uses existing failure reporting

### Requirement: Read the desktop appearance preference for a new sequence

The plugin SHALL use XDG Desktop Portal Settings `org.freedesktop.appearance` / `color-scheme` to obtain the appearance preference for sequential loads without a saved `frame`. Reading the preference SHALL NOT block the compositor thread or make the portal a prerequisite for loading a wallpaper.

#### Scenario: Interpret the portal value
- **WHEN** a sequential load needs a starting frame and Settings returns `1` or `2`
- **THEN** the plugin requests the dark or light embedded still, respectively

#### Scenario: The portal does not supply a usable preference
- **WHEN** Settings reports `0`, returns an unrecognized value, or fails to answer within the request deadline
- **THEN** the plugin treats the appearance as unspecified and uses the sequential fallback

#### Scenario: Other progression modes keep their existing behavior
- **WHEN** the plugin loads a `static`, `random`, or `time` selection
- **THEN** appearance lookup does not affect its frame selection, persistence, or failure behavior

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

### Requirement: Configure wallpaper fades per output

The plugin SHALL accept an optional per-output `fade` setting in `selection.json`. It SHALL be an integer duration in milliseconds from `0` through `5000`, inclusive. Omission SHALL be equivalent to `0`. Invalid values SHALL be reported through the existing invalid-config handling and SHALL NOT replace a working background.

#### Scenario: Omit or disable the fade
- **GIVEN** an output displays a working wallpaper and its next entry omits `fade` or sets it to `0`
- **WHEN** a replacement is applied
- **THEN** it replaces the previous wallpaper without a fade

#### Scenario: Reject an invalid fade setting
- **GIVEN** an output's `fade` is not an integer, is negative, or exceeds `5000`
- **WHEN** the selection file is loaded
- **THEN** the plugin reports the invalid configuration without replacing the working background

### Requirement: Crossfade wallpaper replacements

When a successfully loaded replacement is adopted and its `fade` is positive, the plugin SHALL crossfade from its displayed wallpaper on that output over the configured duration. This SHALL apply to a new file or a new frame from the same file. Each image SHALL retain its own scaling, including its letterbox bars, throughout the transition. Without a previous plugin wallpaper, the first image SHALL appear without a fade.

#### Scenario: Replace a file or advance a frame
- **GIVEN** an output shows a wallpaper and its replacement has a positive `fade`
- **WHEN** the plugin successfully loads a different file or another frame from the same file
- **THEN** the old wallpaper stays visible until the replacement is ready, blends into the new wallpaper, and is fully replaced when the fade finishes
- **AND** no other output starts a fade because of that replacement

#### Scenario: Change between zoom and letterbox
- **WHEN** a replacement crossfades between `zoom` and `letterbox`
- **THEN** the bars fade with the letterboxed image rather than appearing or disappearing abruptly

#### Scenario: Restore an initial wallpaper
- **GIVEN** an output has no previous plugin wallpaper
- **WHEN** a wallpaper with a positive `fade` is first applied
- **THEN** it appears without a fade from the underlying desktop background

### Requirement: Apply pending replacements after the active fade

The plugin SHALL finish an active fade before applying another replacement on that output. It SHALL retain at most the newest eligible pending replacement. A replacement waiting behind a fade SHALL remain pending. Once adopted, it SHALL follow normal application and sequential save behavior without waiting for its own fade to finish. Superseded replacements SHALL NOT be displayed or advance the frame index.

#### Scenario: Multiple replacements arrive during a fade
- **GIVEN** an output is fading to a wallpaper and another replacement is waiting
- **WHEN** a newer replacement is requested and becomes ready before the active fade ends
- **THEN** the active fade finishes and only the newest replacement is adopted next
- **AND** the superseded replacement is not displayed and does not advance sequential progress

#### Scenario: Accept a sequential replacement
- **WHEN** a sequential replacement has successfully loaded but is waiting for the output's active fade to finish
- **THEN** the request remains pending and the saved frame index does not advance for that replacement yet
- **AND** adoption starts its normal sequential save and application result without waiting for its own fade to finish

#### Scenario: A replacement fails during a fade
- **WHEN** a replacement fails to load or prepare for drawing while another fade is active
- **THEN** the active fade finishes, the failure is reported, and the failed replacement does not change the displayed wallpaper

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
