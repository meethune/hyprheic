# Spec Delta

## ADDED Requirements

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
