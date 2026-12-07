# Design

## Context

The worker reads selection settings and decodes one still. The compositor callback uploads it, replaces the output's cached texture, and requests a repaint. The wallpaper pass draws one image with its own scale. The loader currently treats successful adoption as the point at which an application can complete and sequential progress can be saved.

## Goals / Non-Goals

**Goals:** Keep compositor callbacks free of file I/O and decoding. Use the same transition path for files and frames. Bound queued work and GPU texture residency per output.

**Non-Goals:** No new dependency, worker thread, transition style setting, scheduler, picker control, or protocol change. Do not fade from or to an external wallpaper provider.

## Decisions

1. **Read `fade` with the existing per-output settings.** Validate the JSON integer type and the inclusive `0`–`5000` range using the existing config-error path. Default to zero for missing fields and path-only entries. The picker preserves the explicit field on both same-path and new-path saves; it need not write the field where it was omitted. Sequential saves still update only `frame` under the existing compare-and-save contract.
2. **Animate opacity on the compositor using monotonic elapsed time.** Keep decoding and config writes on the existing worker. Upload once on the compositor and adopt the image only after success. For a fade, draw the outgoing wallpaper opaque, then composite the incoming image and its bars at the same increasing opacity. Draw incoming bars only in the uncovered regions so pixels under the incoming image are not blended twice. Compute geometry for each image independently. Use `std::chrono::steady_clock`, existing Hyprland rendering and output damage, and compositor event-loop scheduling while fades are active. Do not sleep or drive GUI/GPU state from the worker. `hyprutils` is already present through Hyprland, but its animation helpers add no needed capability for this scalar interpolation.
3. **Bound interruption handling per output.** Keep the outgoing and incoming textures and at most one newest eligible pending result. Do not chain the fade from a partially blended image or enqueue every replacement. Keep decoded results staged until the output can adopt them rather than keeping a third GPU texture for the duration. When the active fade ends, check that the staged result still belongs to the latest request before attempting upload and adoption. A failed or superseded request never interrupts an active fade. Removal of a selection, output disconnection and unload discard affected render state and pending work using existing lifecycle behavior.
4. **Separate decode readiness from adoption.** A staged request remains pending and does not advance the cursor. Do not keep the worker blocked on an active fade; other outputs must continue to load. Complete requests and return sequential cursor work through the existing loader flow when adopted, not after animation completion. Preserve save-before-next-read ordering for loads queued after an applied sequential frame. The selector's existing bounded wait may expire while the plugin still has a pending replacement; keep the existing saved-but-pending result.

## Risks / Trade-offs

- **Extra GPU memory and rendering during a fade** → Keep only the two displayed textures for the animation, release the old one promptly, and repaint only affected outputs while transitioning. An upload failure keeps the current wallpaper.
- **Wallpapers are not always rendered** → Drive fade completion and pending adoption through the compositor event loop, not solely from the wallpaper draw callback, so a suppressed wallpaper pass or direct scanout cannot keep a request pending indefinitely.
- **Rapid reloads or detach during a fade** → Use the loader's request identities and output lifecycle checks at adoption; clear pending render work on removal and teardown.

## Migration Plan

No migration is required. Existing entries retain hard cuts. Set `fade` to `0` or remove the field and reload to disable fades.
