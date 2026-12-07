# Spec Delta

## ADDED Requirements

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

## MODIFIED Requirements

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
