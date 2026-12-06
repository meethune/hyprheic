# Design

## Context

`heic-inspect` is a headless executable built under `BUILD_TESTING`; the installed package currently contains only the compositor module and license. `src/main.cpp` only checks the Hyprland ABI and returns plugin metadata. See `proposal.md` for why selection is the next step.

On `rednix`, the installed Hyprland portal v1.5.0 does not advertise FileChooser, but the running GTK backend exposes it through the desktop portal. Upstream `main` adds the native `hyprland-file-picker` backend. Use the existing portal interface rather than depend on the availability or CLI of either backend.

## Goals / Non-Goals

**Goals:** Keep one short-lived UI process per invocation and give a future wallpaper consumer a simple, documented file contract. Reuse the existing inspector without changing its output.

**Non-Goals:** No plugin IPC or reload, rendering, image preview by `hyprheic`, timer, daemon, or changes to portal or compositor settings.

## Decisions

1. **Launch a companion, not a plugin dispatcher.** Document `hl.bind("SUPER + SHIFT + B", hl.dsp.exec_cmd("hyprheic-select"))` for a helper on the session PATH. Lua only launches the executable; it does not wait for picker, decode, or I/O. The module does not need to be loaded to select a file.
2. **Use the public desktop portal over GIO D-Bus.** Call `org.freedesktop.portal.FileChooser.OpenFile` for a single file, with no parent window and a HEIC filter as a hint. Follow the portal `Request.Response` protocol, subscribing before the request can finish and distinguishing cancellation from failure. Accept one absolute local path decoded from a local `file:` URI; don't guess from nonlocal URLs or pass an escaped URI to the inspector. Do not launch `hyprland-file-picker` or a GTK picker executable directly or change backend preference.
3. **Snapshot focus before decoding.** Keep the launching `HYPRLAND_INSTANCE_SIGNATURE`; query that instance with `hyprctl -j monitors` as soon as a file is accepted. Require exactly one `focused: true` output with a nonempty `name`; use that name for the rest of the invocation. Do not bind the selection to the output that had focus at launch, a numeric monitor ID, or whichever output has focus after decoding.
4. **Reuse the inspector and show its text.** Spawn `heic-inspect` with the selected path as one argv entry, not shell text. Exit status gates saving; don't parse the summary or infer success from its contents. Use a standard GTK 4 window with a read-only, scrollable, copyable text view for the summary or diagnostic. On success, show the target output and save status in the same window. Never hand the image to a display widget. Use GIO for subprocesses and JSON-GLib for monitor JSON and config parsing; both dependency paths stay out of the compositor module.
5. **Use one XDG config file, not Lua or a runtime cache.** `$XDG_CONFIG_HOME/hypr/hyprheic/selection.json` is `hyprheic`'s own convention, defaulting to `$HOME/.config` as the XDG base (ignore a relative XDG base). The file is a UTF-8 JSON object mapping output names directly to absolute paths, e.g. `{"DP-1":"/home/user/Pictures/Sky.heic"}`. The selection is a persistent user preference and is not tied to a running compositor. Treat a missing file as empty and a malformed file as an error. Serialize only the short read/merge/replace transaction across helpers. Write a temporary file in the same directory and atomically rename it after successful writing; don't lock while the chooser or inspector runs. Do not overwrite unrelated monitor entries or silently reset invalid config.
6. **Install the companion and inspector through the shared CMake build.** Separate helper/inspector build and install rules from `BUILD_TESTING`, with an explicit plugin-only build that does not require the GUI SDKs. Install the companion and inspector together, with deterministic inspector lookup in the installed layout. Expose the tools through a Nix package and document the CMake install path for non-Nix users; `hyprpm` can retain its module-only path. Neither install enables a bind or any systemd unit.

## Risks / Trade-offs

- **Chooser/backend behavior:** The public FileChooser interface is present on `rednix`; an actual dialog round trip is not yet tested. Test the configured backend with the user's approval; do not build an unreleased portal or require the native binary. A backend may render its own chooser thumbnails; `hyprheic` never displays an image.
- **Monitor timing:** Focus is sampled immediately after the portal returns acceptance, not inside the picker's click event. A focus change in that interval can affect the result. Test with two outputs and verify a focus change during inspection cannot change the saved key.
- **Development SDKs:** GTK 4 and JSON-GLib runtimes are present on `rednix`, but the local build host does not resolve their development modules. Report missing or incompatible tools before changing the environment. On `rednix`, check the exact locked build plan and stop if anything other than `hyprheic` would need to compile; do not substitute an unapproved SDK or portal build.

## Migration Plan

There is no existing selection file to migrate. Install the tools, then add the bind manually if desired. The first successful save creates the config. Removing the bind disables the workflow; uninstalling the tools does not delete the user's choices.

## References

- [Hyprland binds](https://wiki.hypr.land/configuring/core/binds/) and [v0.57 dispatchers](https://wiki.hypr.land/0.57.0/configuring/core/dispatchers/)
- [Desktop FileChooser](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.FileChooser.html) and [Request](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Request.html) protocols
- Hyprland backend declarations: [v1.5.0](https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/v1.5.0/hyprland.portal) and [upstream main](https://github.com/hyprwm/xdg-desktop-portal-hyprland/blob/main/hyprland.portal)
- [XDG Base Directory Specification](https://specifications.freedesktop.org/basedir/latest/)
