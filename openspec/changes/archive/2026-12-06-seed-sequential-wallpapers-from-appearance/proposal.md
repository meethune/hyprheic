# Proposal

## Why

Some HEIC wallpapers identify light and dark stills, but sequential playback always starts at frame `0` when there is no saved cursor. Use that embedded choice to start a new sequence in the current desktop appearance, then keep the existing sequential progression.

## What Changes

- Read the desktop preference from XDG Desktop Portal Settings (`org.freedesktop.appearance`, `color-scheme`) when a sequential load has no saved `frame`.
- Resolve light and dark starting indices from Apple `apr` or `h24.ap` metadata without changing public frame numbering. If there is no usable match, start at frame `0` and use the existing numeric sequence.
- Preserve saved indices, including explicit `frame: 0`. When the picker saves a different path in sequential mode, omit `frame` so the new selection can choose its start. Keep the existing post-adoption cursor update and wrap.
- Leave `static`, `random`, and `time` behavior unchanged. Do not add live theme switching, a timer, a progression mode, or a config field.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `heic-decoding`: Read and resolve supported embedded appearance indices without requiring a time-of-day schedule.
- `wallpaper-rendering`: Use desktop appearance and embedded indices to seed only a new sequential run.
- `wallpaper-selection`: Distinguish a fresh sequential selection from a saved frame cursor when persisting a path.

## Impact

Affects primary-image metadata parsing, initial sequential selection in the load worker, and picker persistence. The worker will need access to the session Settings portal; the build must account for GIO independently of the optional selector. No installed service or compositor reconfiguration is needed.
