# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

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
