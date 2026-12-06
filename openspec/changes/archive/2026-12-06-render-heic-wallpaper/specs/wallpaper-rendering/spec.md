# Wallpaper Rendering

## Purpose

Render a configured HEIC still image as each Hyprland output's desktop background and restore saved choices when the plugin loads.

## ADDED Requirements

### Requirement: Restore and reload wallpapers per output

The plugin SHALL load saved wallpaper settings for connected outputs at startup without blocking the compositor on file I/O or decoding. It SHALL provide a documented manual reload for one or all outputs. Outputs with no selection SHALL keep their normal background; a valid all-output reload SHALL restore the normal background on outputs whose entries were removed.

#### Scenario: Restore two saved selections
- **GIVEN** two connected outputs have distinct valid entries and another has no entry
- **WHEN** the plugin starts
- **THEN** each configured output shows its own saved path, scale, and frame behind applications
- **AND** the unconfigured output keeps its normal background

#### Scenario: Reload manual config edits
- **WHEN** the user edits `scale` or `frame` and reloads that output
- **THEN** the plugin applies that output's edited setting without changing other outputs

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

The plugin SHALL render the top-level still image specified by `frame`, defaulting to `0` (the primary item). Other indices SHALL follow the decoder's defined top-level item order. The plugin SHALL NOT advance frames automatically.

#### Scenario: Restore a non-primary frame
- **WHEN** startup reads `frame: 1` for a HEIC with a decodable secondary still image
- **THEN** the output displays that item and keeps displaying it until the wallpaper is changed

### Requirement: Keep the last working background on load failure

The plugin SHALL adopt a replacement only after it is ready to draw. Failed or superseded loads SHALL NOT replace the current background or modify saved choices. The plugin SHALL report failures and SHALL remove its own drawing on unload without changing saved choices.

#### Scenario: A requested replacement fails
- **GIVEN** an output displays a working wallpaper
- **WHEN** the replacement cannot be read, has an invalid scale or frame, or cannot be uploaded
- **THEN** the current wallpaper remains visible and the failure is reported

#### Scenario: A newer load overtakes an older one
- **WHEN** two reloads target the same output and the older one finishes last
- **THEN** the older result is not applied over the newer request

#### Scenario: Unload during a load
- **WHEN** the plugin is unloaded while a wallpaper update is queued or in progress
- **THEN** queued and unpublished updates are discarded, and the normal background is restored when unload completes
- **AND** an active read or decode can delay unload; its result is not applied during teardown
- **AND** the saved config remains unchanged
