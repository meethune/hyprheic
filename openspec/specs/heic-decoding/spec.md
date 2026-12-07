# HEIC Decoding

## Purpose

Read the primary image and its associated metadata from a local HEIC wallpaper file so a caller can inspect the result without starting Hyprland or keeping the source open.

## Requirements

### Requirement: Decode the primary HEIC image

The decoder SHALL accept a local HEIC file and return the primary image's item ID, the number of top-level images, and decoded RGBA8 pixels with their dimensions and row stride. It SHALL NOT decode secondary top-level images for this operation.

#### Scenario: Tiled HEIC with multiple top-level images
- **WHEN** the decoder reads a valid HEIC file containing several tiled images
- **THEN** it returns the fully decoded primary image and reports the top-level image count
- **AND** it does not return or decode the secondary top-level images

### Requirement: Retain image data and primary metadata after close

A successful result SHALL keep the pixels and source image metadata usable for its lifetime after closing the input. It SHALL expose source bit depth and alpha presence when known, the embedded color profile when present, and each primary image metadata block's ID, type, content type when present, and unmodified payload as returned by the decoder.

#### Scenario: Primary image with an ICC profile and XMP
- **WHEN** the caller reads pixels, color profile, and metadata from a returned result after the input has been closed
- **THEN** the decoded pixels and ICC profile are available
- **AND** the XMP block's identifiers and payload are available without reopening the file

#### Scenario: Primary image without optional metadata
- **WHEN** a valid primary image has no embedded color profile or associated metadata blocks
- **THEN** it decodes successfully and reports those fields as absent

### Requirement: Inspect a decoded HEIC without a compositor

A developer command SHALL accept one path and print the primary image ID, top-level image count, dimensions, decoded pixel format and row stride, available source image and color-profile information, and metadata block IDs, types, and sizes. It SHALL also show a readable `h24` timetable when present and usable, or identify unusable `h24` metadata without failing an otherwise successful inspection. It SHALL NOT print raw pixel or metadata payloads or write an image file.

#### Scenario: Inspect the sample wallpaper
- **WHEN** the command inspects `images/Tech_Factory.heic`
- **THEN** it exits successfully and reports item 61, five top-level images, a 5120 by 2880 RGBA8 result, the source's 8-bit depth and lack of alpha, an embedded ICC profile, and a 2,616-byte XMP block
- **AND** its output includes the actual decoded row stride without printing raw pixels or XMP
- **AND** it shows `00:00 → 123`, `06:30 → 61`, `11:00 → 184`, `17:30 → 245`, and `22:00 → 306` in that order as time-to-item-ID mappings

#### Scenario: Inspect an ordinary still without h24 metadata
- **WHEN** the command inspects a valid HEIC without `h24`
- **THEN** it reports the usual image summary without a schedule or schedule error

#### Scenario: Inspect a decodable file with unusable h24 metadata
- **WHEN** the command inspects an otherwise valid HEIC with unusable `h24` data
- **THEN** it prints the usual successful image summary and identifies the schedule problem without dumping its payload

### Requirement: Report HEIC read and decode failures

The decoder SHALL return a descriptive error rather than a partial result if the file cannot be read or its primary image or associated data cannot be loaded. The inspection command SHALL give a diagnostic and a nonzero exit status on failure and SHALL NOT print a success summary.

#### Scenario: File missing or malformed
- **WHEN** the path is missing or the input is not a readable HEIC image
- **THEN** the command exits nonzero and identifies the failed operation

#### Scenario: HEVC decoder unavailable
- **WHEN** the file needs an HEVC decoder and none is available
- **THEN** the command exits nonzero with a diagnostic identifying the unavailable decoder

### Requirement: Decode one selected top-level HEIC still image

The decoder SHALL accept a zero-based still image index and decode only that item into RGBA8. Index `0` SHALL be the primary image; other top-level still items SHALL follow in ascending item-ID order. Tiles, thumbnails, auxiliary images, and timed samples SHALL NOT be independently indexed. An unavailable, unsupported, or out-of-range item SHALL produce a descriptive error, not a fallback image.

#### Scenario: Select the primary or a secondary still image
- **GIVEN** a HEIC with a primary item and multiple distinct top-level still images
- **WHEN** the caller requests frame `0` or a valid positive index
- **THEN** frame `0` decodes the same item as primary inspection, and a positive index decodes the corresponding remaining item in ascending item-ID order
- **AND** the decoder does not decode any unselected top-level image for that request

#### Scenario: Reject an invalid frame index
- **WHEN** the caller requests an index outside the top-level still image range
- **THEN** the decoder returns an error identifying the unavailable frame instead of returning the primary image

### Requirement: Interpret an embedded h24 wallpaper schedule

The HEIC reader SHALL interpret a supported `h24` schedule attached to the primary image. It SHALL resolve schedule indices to top-level still items without changing the existing public frame order or decoding unselected stills. It SHALL distinguish absent, usable, and unusable schedules. Unsupported schedule variants SHALL NOT be treated as `h24`.

#### Scenario: Resolve the schedule when the primary is not first
- **GIVEN** a supported `h24` file whose schedule image order differs from the public primary-first frame order
- **WHEN** the schedule is read
- **THEN** each time entry resolves to the intended still item, not the public frame at that numeric index
- **AND** direct requests for public frame indices keep their existing mapping

#### Scenario: Reject unusable schedule data
- **WHEN** the `h24` payload cannot be parsed or has no usable timetable, an invalid time, or an invalid still index
- **THEN** the schedule is reported as unusable rather than selecting an arbitrary item
- **AND** ordinary still decoding does not require valid `h24` data

#### Scenario: Reject ambiguous item order
- **WHEN** the top-level stills' item-info order disagrees with ascending item-ID order
- **THEN** the `h24` schedule is reported as unusable instead of guessing the authored index mapping
- **AND** public frame numbering is unchanged

### Requirement: Resolve embedded light and dark stills

The HEIC reader SHALL resolve supported Apple appearance indices in primary-image XMP (`apr` or `h24.ap`) to top-level stills. It SHALL validate the index and authored order without changing public frame numbering. A missing, malformed, conflicting, or ambiguous mapping SHALL NOT select a still for that appearance.

#### Scenario: Resolve standalone appearance metadata
- **GIVEN** an `apr` mapping with valid light and dark indices in a supported authored order
- **WHEN** the reader resolves either appearance
- **THEN** it identifies the intended still, even when its authored index differs from its public frame index
- **AND** it does not decode any unselected still

#### Scenario: Resolve appearance independently of the timetable
- **GIVEN** a supported `h24` payload with a usable `ap` mapping but no usable `ti` timetable
- **WHEN** the reader resolves the mapped appearance
- **THEN** it identifies the intended still
- **AND** the file does not gain a usable time-of-day schedule

#### Scenario: Do not guess an appearance match
- **WHEN** the requested appearance has no valid index, the supported mappings disagree on that appearance, or the top-level authored order is ambiguous
- **THEN** the reader returns no usable match for that appearance
- **AND** ordinary still decoding and public frame numbering remain unchanged
