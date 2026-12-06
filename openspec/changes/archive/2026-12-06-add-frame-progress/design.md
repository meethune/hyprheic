# Design

## Context

`wallpaper-config` reads `selection.json` for the selector and the plugin. `CWallpaperLoader` reads config and decodes on a worker, then applies a current result on the compositor thread. The decoder already defines the still-image order: primary first, then the remaining top-level item IDs in ascending order. See [proposal.md](proposal.md) for scope.

## Goals / Non-Goals

**Goals:** Reuse the existing `frame` field and wallpaper load path. Keep configuration I/O on the worker and keep the existing image order.

**Non-Goals:** A separate cursor or state file, a timer, or changes to the standalone inspector.

## Decisions

- **Select the index using the opened image.** Make the existing wallpaper decode path choose the index once the top-level frame count is known, then decode that single item. This avoids reopening or decoding the primary just to count frames. Keep the decoder's explicit-index behavior unchanged; fallback for an invalid static setting belongs to wallpaper selection, not to all decode callers.
- **Use `frame` for both manual selection and the sequential cursor.** An absent `progress` is `static`. The picker preserves `progress` and keeps its existing `frame` behavior on same-path and new-path saves. No second counter is needed.
- **Save the cursor after application, not after decoding.** Hand the next index back to the worker only after the compositor accepts the current result. Use the existing locked, atomic config update to change just that output's `frame`. Process the update before the next load for that output reads the cursor. Synchronous writes in the compositor callback would violate the existing I/O boundary.

## Risks / Trade-offs

- Re-read under the shared picker/plugin lock and skip the cursor update if the entry already differs. A text editor does not take that lock; a save between the locked reread and the atomic replacement can be overwritten. Manual edits should be saved between loads.
- An invalid static index and a valid index whose image fails to decode are different cases. Only an invalid index falls back to `0`; the existing load-failure behavior still applies to decode and upload failures.
