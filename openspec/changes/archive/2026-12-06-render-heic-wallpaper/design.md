# Design

## Context

`hyprheic-select` already captures an output name from the originating instance, runs `heic-inspect`, and atomically writes a path. The plugin itself only checks the ABI. See `proposal.md` for scope. Keep the compositor integration on the exact Hyprland SDK and keep disk I/O and decoding off the compositor thread.

## Goals / Non-Goals

**Goals:** Use one config contract for the writer and renderer, download or install no scaling dependency, and keep a working wallpaper visible until its replacement is ready.

**Non-Goals:** New controls, preview, automatic frame changes, a watcher or daemon, timed HEIF sequences, and new HDR or ICC color-management behavior.

## Decisions

- **Reuse the existing config transaction.** Keep the XDG path and output-name keys. Store values such as `{"DP-1":{"path":"/home/user/Pictures/Sky.heic","scale":"zoom","frame":0}}`; the key is the display identifier. Read legacy strings and default omitted options, validate explicit values, and preserve other outputs when writing. Retain the lock and atomic rename. Same path preserves scale and frame; a different path preserves scale and resets frame to zero. Share config validation between plugin and selector instead of maintaining a second JSON parser. Keep GTK out of the plugin, and flag missing JSON-GLib SDKs before changing dependencies or pins.
- **Use explicit reloads, not a watcher.** Startup and the plugin's manual reload command read the same saved config. The helper asks the instance captured at launch to reload only the output captured at acceptance, and only after save succeeds. The request conveys an output identifier, not a file path. Acknowledge queueing promptly and expose a request outcome so the helper can distinguish an applied texture from a failed, superseded, or still-pending load. The helper's wait is bounded and off the compositor thread. If IPC is unavailable, the saved entry remains available at next startup; do not claim application. An all-output manual reload also clears plugin backgrounds for entries intentionally removed from a valid file.
- **Decode one still item per load.** Use the primary ID at index zero, then the other top-level IDs in ascending order. Keep primary-only inspector behavior and let libheif assemble tiles for the selected item. Reject out-of-range or unsupported items rather than selecting another image. The wallpaper decoder checks a per-context pixel limit before decoding and packs opaque RGBA without multiplying premultiplied pixels twice.
- **Decode on a background thread, publish on the compositor thread.** Read the config and decode on one background thread. Ignore stale results by output and request generation. Upload and swap on the compositor thread; request damage only after success. On unload, disconnect callbacks and request the thread to stop, discarding queued loads and unpublished results. Join any active load before releasing the module; prompt unload during a stalled read or decode is not a requirement. Leaving or resuming independent output mode drops cached state and reloads from config when appropriate, without changing saved settings.
- **Compose with the renderer, not a CPU resize.** At the pinned revision, `Renderer.cpp` emits `RENDER_POST_WALLPAPER` after `renderMonitorBackground` and before bottom layers/windows. Use that stage and Hyprland's render pass, verifying coverage in the actual monitor scene. Fit a centered rectangle in output-local transformed pixel coordinates: `max(outputWidth/imageWidth, outputHeight/imageHeight)` for zoom; `min(...)` for letterbox. Clip to the output, use an opaque black backdrop for letterbox bars, and let the renderer sample the cached texture. Rotation, scale, or mode changes update geometry rather than decoding again. Do not stop or reconfigure an existing wallpaper provider.

## Risks / Trade-offs

- Renderer internals and texture format are version-specific → keep the ABI guard before initialization, check stage order against the pinned source, and verify on the real compositor with asymmetric content, output transforms, and distinct color channels.
- A slow decode or GPU upload can delay a replacement → keep file I/O and decode out of callbacks, bound outstanding work, check upload limits, upload only on change, and retain the previous texture on failure. Do not add a CPU resizer in this change.
- Save can succeed but apply can fail → report both independently; don't roll back a successfully saved choice or let an old result overwrite a newer request.
- An active read or codec call can delay unload or shutdown → document the limitation. Keep the single-module `hyprpm` install rather than requiring a helper process and IPC for this case. Keep the desktop selector optional and GTK out of the module. Do not install packages, change pins, compile dependencies on `rednix`, or deploy to a live session without addressing the relevant restriction with the user.

## Migration Plan

Read legacy entries without rewriting the file on startup; write structured values when saving a selection. Back up the old file before downgrading: older selectors require path strings, so restore that backup or reduce object entries to their paths. Unloading the new plugin removes its backgrounds without deleting config or changing the original wallpaper provider.
