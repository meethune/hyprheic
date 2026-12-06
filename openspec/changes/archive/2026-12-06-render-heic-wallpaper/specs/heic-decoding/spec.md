# HEIC Decoding

## ADDED Requirements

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
