# Design

## Context

The picker currently writes `frame: 0` for a different path, and the config reader normalizes absent or invalid `frame` to zero. The worker chooses the frame before decoding; only successful adoption schedules a cursor write. The `h24` reader already bounds XMP and plist parsing and uses a primary-image item-order check to avoid guessing authored indices.

## Goals / Non-Goals

**Goals:** Keep a single `frame` cursor; use the existing worker, decoder, and adoption path; distinguish a fresh selection from a saved zero; test without changing desktop appearance or depending on a host portal.

**Non-Goals:** No theme subscription, automatic reload, new config fields, `solar` support, or changes to `static`, `random`, `time`, fades, or IPC. Do not present the Apple metadata convention as a published standard.

## Decisions

1. **Use the Settings portal on load.** Read `org.freedesktop.appearance` / `color-scheme` via `org.freedesktop.portal.Settings` on the session bus. The portal defines `1` as dark, `2` as light, and `0` or unknown values as no preference. Use an internal bridge that validates the unsigned value and bounds D-Bus wait time. Keep connection and request work off the compositor thread and use a fake Settings service for integration tests. Do not use toolkit themes or desktop-specific settings as alternative inputs. Use GIO without pulling GTK into the plugin.
2. **Treat appearance as a separate result.** Share the existing bounded primary XMP and binary plist parsing. Read `l`/`d` from standalone `apr`, or from `ap` under `h24`, without requiring a valid `ti` table to use a safely parsed appearance mapping. Resolve only a nonnegative, in-range index for the requested appearance. Reuse the existing unambiguous authored-order check, then map the resulting item ID back to its public primary-first index. If both supported tags supply different usable items for the same preference, there is no unambiguous match; use the normal sequential fallback. Ordinary inspection and decoding must not depend on the portal.
3. **Represent an unseeded sequence with an omitted `frame`.** Preserve field presence in the parsed selection, including for locked compare-before-write. A valid saved index wins even when it is zero; a present invalid cursor keeps the existing fallback to zero. Only omission makes an appearance lookup eligible. On a different path in sequential mode the picker omits `frame`; on the same path it preserves the cursor or its absence. Other modes keep their existing save behavior. This avoids an additional cursor or resetting progress at startup.
4. **Advance from the frame actually adopted.** Choose the start before decoding in the existing worker using the same opened file, without decoding unselected images. After adoption write the next public index, including a wrapped `0`, through the existing locked persistence path. A failed or superseded application does not write a cursor. If a valid metadata-selected still itself fails to decode, retain the existing load-failure behavior rather than trying another frame.

## Risks / Trade-offs

- Portal absent, slow, or returning no recognized preference → fall back to frame `0`; do not make an optional preference a wallpaper load failure.
- Undocumented or ambiguous container ordering → require the same supported mapping as `h24`; fall back rather than guessing.
- A picker save races the worker's cursor write → keep the existing lock and comparison, and distinguish an absent cursor from an explicit zero.

## Migration Plan

No migration. Existing explicit `frame` values keep their meaning. To reseed an existing sequential selection, remove its `frame` while no load or save is pending, then reload that output. A different path saved by a newer picker starts without a cursor.
