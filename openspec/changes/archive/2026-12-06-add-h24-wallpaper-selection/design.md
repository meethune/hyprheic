# Design

## Context

`heic-inspect` currently reports metadata attached to the decoded primary item. The wallpaper worker opens the container and selects a still before decoding pixels. The public frame API moves the primary item to index zero and sorts remaining stills by item ID. The compositor receives only a decoded result and already handles replacement, fade, and failure reporting.

## Goals / Non-Goals

**Goals:** Share one `h24` reader between inspection and runtime. Select a still without decoding the primary first or opening the wallpaper twice. Make time and item-order decisions testable without changing the host clock.

**Non-Goals:** No timed callbacks or systemd units, no solar or appearance policy, and no new protocol or frame cursor. Do not emulate undocumented macOS refresh behavior.

## Decisions

1. **Parse metadata before selecting pixels.** From the open libheif container, read the XMP attached to the primary item and locate `h24` by the Apple namespace URI, not by XML prefix. Decode the base64 and binary plist, interpreting `ti` as pairs of still index and fraction of a day; ignore `ap` for selection. Use bounded metadata reads and existing parsers rather than writing a general-purpose XML or plist parser. Verify packaging and SDK availability before adopting a parser dependency; do not require a shell command or interpreter to select a wallpaper. Keep absent and unusable schedules distinct from image decode failure in the inspector.
2. **Resolve by still item ID.** Keep public primary-first indices separate from the order used by `h24` authors. The sample's two orders agree, so it does not establish the general mapping. Use a synthetic fixture with distinct images and a non-first primary to distinguish container order from the public order; establish the fixture's expected index-to-item mapping independently of the plugin using container layout and the authoring convention. Do not use libheif enumeration order without verifying its behavior, and do not pass an unchecked `i` to the public frame decoder. If compatibility evidence can't resolve an ordering case, narrow or clarify supported files before implementing that case rather than silently selecting a different still.
3. **Compare local wall-clock times, not elapsed time since midnight.** Sort entries by their time, use the last entry at or before the sampled local time, and wrap before the first. Normalize boundaries consistently for display and selection so encoded minute values such as `06:30` do not slip a clock tick from floating-point rounding. Accept repeated image indices at different times. Reject conflicting entries at the same effective time rather than choosing by input order. Read the clock on the worker at load time and test the pure selection logic with explicit times.
4. **Reuse the current load and inspector flows.** Only a time-mode load needs to interpret the schedule. If it cannot select a still, use the existing output-specific load error rather than silently falling back. An otherwise valid image remains inspectable and usable in existing modes even when its schedule is bad. Successful time-mode loads do not enqueue sequential persistence. The existing picker already shows the inspector's text and preserves `progress` when saving a selection.

The supported `h24` subset requires the top-level stills' serialized item-info order to match ascending item IDs. When these orders disagree, the reader reports an unusable schedule rather than asserting which order the author intended. It also rejects binary plist integer encodings wider than 64 bits before libplist can narrow them. Neither check changes direct frame numbering or sequential progression.

## Risks / Trade-offs

- **Misinterpreting an image index** → Require a distinguishing fixture and check the resolved IDs on the real sample, not just the expected count.
- **Optional metadata on valid stills** → Keep timetable diagnostics separate from ordinary image decoding. Only an explicitly time-driven load requires a usable timetable.
- **Clock shifts or timezone changes** → Re-evaluate local civil time on the next load; nothing happens just because time passed.
- **New native parser input and packaging** → Limit payload size, avoid external XML resolution, and verify the same dependency configuration through the shared CMake build and Nix packaging. On `rednix`, stop if any dependency would need to compile.

## Migration Plan

No migration. Set `progress` to `time` to opt in or restore the previous mode to opt out. Existing path-only and object entries retain their previous behavior unless changed explicitly.
