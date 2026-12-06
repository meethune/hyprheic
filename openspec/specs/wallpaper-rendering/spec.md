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
- **WHEN** the user edits `scale`, `frame`, or `progress` and reloads that output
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

The plugin SHALL use the per-output `progress` setting to choose a frame on load, using the decoder's existing top-level still image order. The supported modes SHALL be `static` (the default), `random`, and `sequential`. In `static` mode the plugin SHALL use the manually configured `frame` or fall back to frame `0` (the primary item) if the value is missing or invalid. Wallpaper loads in `static` mode SHALL NOT update the saved index.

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

For `progress: sequential`, the plugin SHALL start with frame `0` and use the saved `frame` on subsequent loads. After successfully applying the chosen frame, the plugin SHALL save the next index in the same output's `frame` field, wrapping to `0` after the last index. Failed or superseded loads SHALL NOT advance the index.

#### Scenario: Display both frames and wrap to the first
- **GIVEN** a two-frame HEIC configured with `progress: sequential` and no saved index or `frame: 0`
- **WHEN** three loads complete successfully
- **THEN** the output displays frames `0`, `1`, and `0` in that order
- **AND** the saved `frame` after each load is `1`, `0`, and `1`, respectively

#### Scenario: Resume using the saved index
- **GIVEN** a successful sequential load saved `frame: 1`
- **WHEN** the plugin is unloaded and loaded again with the same selection file
- **THEN** it displays frame `1` before updating the saved index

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
