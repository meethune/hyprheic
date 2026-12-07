# Spec Delta

## MODIFIED Requirements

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

## ADDED Requirements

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
