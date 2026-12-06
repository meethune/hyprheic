# Design

## Context

The wallpaper worker reads `selection.json`, decodes the requested item, and saves the sequential cursor after compositor acceptance. Its completion callback on the compositor event loop already logs diagnostics. A config read is shared by the outputs in one reload, but a failure currently comes back through each affected output's job. A cursor-save failure reaches the log after the wallpaper has already applied. See [proposal.md](proposal.md) for the motivation.

## Goals / Non-Goals

**Goals:** Classify actionable completions at their source and show concise native toasts on the compositor event loop. Keep full diagnostics and existing external results.

**Non-Goals:** Do not add a notification daemon, a `hyprctl` subprocess, new config or state files, or any change to which frame is loaded or saved.

## Decisions

- **Carry diagnostic kind and context, not just text.** Use a small internal diagnostic that distinguishes shared config failure, output-specific load or apply failure, and cursor-save failure. Preserve the reload identity, output where applicable, and original diagnostic. Classify at the source rather than parsing strings. Keep the existing request status text; a failed cursor save does not undo an applied texture.
- **Notify from the compositor callback only.** After the loader discards superseded results, use the target SDK's `HyprlandAPI::addNotificationV2` with the plugin handle. The worker does not call Hyprland APIs. Keep translation to concise toast text separate from detailed logging; an unavailable notification must not affect the wallpaper or its request result. This avoids external notification dependencies and leaves the standalone tools' diagnostics unchanged.
- **Deduplicate shared failures by request identity.** For jobs sharing a failed config read, notify for the first eligible completion of that request. Keep the bookkeeping bounded to in-flight work. A fresh reload can notify again. Do not classify a disconnected output, a missing optional selection, or a superseded completion as actionable.

## Risks / Trade-offs

- A toast may appear on a different monitor than the affected wallpaper → include the output name for output-specific failures.
- An attempted cursor write can fail after the wallpaper is visible → use a warning that explicitly distinguishes what applied from what was not saved.
- Consecutive manual reloads of a broken file can repeat the toast → coalesce duplicates within a request without hiding failures from later attempts.

## Migration Plan

No config migration. Build against the exact target SDK as usual; rolling back the module leaves saved selections untouched.
