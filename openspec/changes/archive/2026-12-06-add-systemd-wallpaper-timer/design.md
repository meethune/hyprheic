# Design

## Context

`selection.json` and the renderer are already keyed by output name. `connectedOutputs()` excludes disabled monitors and mirrors; the loader owns disk I/O, timetable resolution, and pixel decoding. The existing bare reload queues every independent output and can advance a sequential cursor or reroll a random choice. The user timer must not call that path indiscriminately.

## Goals / Non-Goals

**Goals:** Keep the clock trigger outside the compositor, pass a single request to one intended Hyprland instance, and use the plugin's existing output, worker, and renderer lifetimes.

**Non-Goals:** No embedded timer, per-display units, persistent scheduler state, parsing HEIC metadata in the service, or changes to picker and ordinary reload semantics.

## Decisions

1. **Use a periodic calendar timer, not per-file alarms.** Start with a once-per-minute local wall-clock trigger and explicit timer accuracy. The minute cadence is a proposed default, not a guarantee of an exact boundary or completion time. On a late trigger, use the current local time and do not replay missed stills. Generating exact alarms per HEIC would require the service to track selections, hotplug, file changes, and clock changes separately from the plugin.
2. **Bind the one-shot explicitly to the session.** Use the full instance signature from a dedicated, opt-in session handoff to the user manager (for example, set a `HYPRHEIC_INSTANCE_SIGNATURE` value from the intended session at startup). Use `hyprctl -i` with that signature for both refresh and status; do not use an instance index, choose the first live compositor, or key off focus. Document re-registration after a compositor restart and how to avoid a shared or nested session overwriting the chosen target. An unset/stale signature sends no request to another instance. The service distinguishes a skipped or unavailable target, a rejected request, a timeout, and a completed check. Wait for the exact validated queue token with a bounded deadline; do not claim adoption from a queued reply or infer presentation from `applied`.
3. **Give the plugin a dedicated time-only refresh operation.** Enumerate enabled non-mirror outputs through the existing compositor adapter and filter them using one settings read on the worker. Sample local time once per refresh so a slow decode on one display cannot put another display on the opposite side of the same boundary. Missing and non-time entries are no-ops, not removal jobs. Do not reuse bare reload's unconditional supersession: a timer tick must not cancel outstanding manual, picker, or restore work on an output it skips. If explicit work is already pending, leave it in charge; the next refresh can reevaluate that output. Use existing freshness and output-lifetime checks so stale scheduled results cannot override newer work or resurrect a detached or mirrored output.
4. **Compare against the adopted wallpaper, not the saved cursor.** Carry the resolved HEIF item identity and enough source identity to distinguish an unchanged file from a different or replaced file, together with effective scaling. Do not rely on pathname or item number alone. Compare against the current adopted target, including the destination of an in-flight fade. Keep I/O off the compositor thread, suppress unnecessary texture replacement, fades, and repaint requests, and avoid pixel decoding for an unchanged still when the existing worker can prove the match before decode. Use the existing upload/fade path for changed stills and retain the previous wallpaper on failure. Per-output failures must not stop the rest of the refresh.
5. **Ship inactive units and a bounded one-shot entry point.** Use the shared packaging path for the units/helper and resolve the installed executable paths without relying on an interactive shell's `PATH`; verify both the staged CMake install and Nix output. Keep the scheduler independent of the GTK picker. Document selecting the session, trying the one-shot first, reading its status/journal, enabling the timer explicitly, and disabling it. The setup instructions replace the outdated scheduling paragraph in `README.md`.

## Risks / Trade-offs

- **A wall-clock trigger can be late** → Each refresh resolves the current timetable state; no guaranteed exact transition, catch-up animation, or wake from suspend is required.
- **Polling adds file and metadata reads** → Limit work to time-driven outputs and do not replace a matching image. Avoid a cache or separate daemon unless measurement justifies it.
- **The user manager can outlive a desktop** → Verify the explicitly selected signature and never fall back. Record that a stale or unset target was skipped, not that a wallpaper was applied.
- **A broken time selection can fail repeatedly** → Preserve its last working wallpaper, keep failures observable, and document how to diagnose or disable the timer. Do not add a retry loop or new notification settings.

## Migration Plan

No settings migration. Install the units without activation. An operator binds the intended desktop, verifies the one-shot, then enables the timer if desired. Disabling the timer stops automatic refresh; startup restore, picker, and manual reload still work.
