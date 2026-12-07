# Use hyprheic

[Install hyprheic](install.md) first. Load the plugin to display wallpapers; the inspector works without a running compositor. The picker and scheduler are optional, and you can configure wallpapers by editing a JSON file without the picker.

## Select a wallpaper

With `hyprheic-select` on your Hyprland session's `PATH`, run it from a terminal or add this opt-in bind to `hyprland.lua`:

```lua
hl.bind("SUPER + SHIFT + B", hl.dsp.exec_cmd("hyprheic-select"))
```

The helper uses the desktop's configured [FileChooser portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.FileChooser.html). A Hyprland portal without a native FileChooser needs a backend such as `xdg-desktop-portal-gtk`. The helper captures the output focused when the chooser returns, not when the keybind was pressed. On success it saves the selection and asks the originating Hyprland instance to apply it to that output. The result window keeps the copyable `heic-inspect` summary and reports save and application separately; it does not preview the image. If the plugin isn't loaded or application fails or remains pending, the saved entry is still available on the next load.

## Configure wallpapers

The picker saves the absolute path in `$XDG_CONFIG_HOME/hypr/hyprheic/selection.json` (usually `~/.config/hypr/hyprheic/selection.json`). You can also create or edit this file yourself. It is keyed by Hyprland output name:

```json
{
  "DP-1": { "path": "/home/user/Pictures/Sky.heic", "scale": "zoom", "frame": 0 }
}
```

Edit `scale`, `frame`, `progress`, and `fade` in the file; the chooser does not expose these options. `zoom` centers and crops to fill; `letterbox` centers the whole image with black bars. Frame `0` is the HEIC primary still image; subsequent frames follow the remaining top-level still image IDs in ascending order. `fade` is an integer from `0` to `5000` milliseconds. Omitted values and legacy path-only strings default to `zoom`, frame `0`, `static`, and no fade (`0`), subject to the sequential mode's first-frame rule below.

Selecting a new path retains the output's `scale`, `progress`, and `fade`. The picker omits `frame` in sequential mode so the next load can use desktop appearance; in other modes it resets `frame` to `0`. Selecting the same path preserves its settings. Other outputs' choices are preserved. Cancellation or a failed save leaves the previous file unchanged. Before downgrading to a selector that only understands path strings, back up the current file and replace each settings object with its `path` value.

Wait for pending reloads or startup restoration to finish before saving a manual edit. A text editor does not take the lock shared by the plugin and picker, so a concurrent save may be overwritten.

### Frame selection

`progress` controls frame selection on each load, not on each repaint:

- `static` uses the configured `frame`, falling back to `0` for a missing or invalid index. It does not update the config.
- `random` picks a random frame without updating the config. It can pick the same frame twice.
- `sequential` uses a saved `frame`, including `0`. If `frame` is omitted, it reads the desktop's light/dark preference from the Settings portal and uses the matching still from supported Apple `apr` or `h24.ap` metadata. Without an unambiguous match it starts at `0`. After applying a frame, it saves the next public index in `frame`, wrapping to `0` after the last frame. Failed or superseded loads do not advance it. To reseed an existing selection, remove `frame` while no load or save is pending, then reload the output. Theme changes do not automatically reload or reseed a wallpaper.
- `time` uses the file's embedded `h24` timetable. On startup or reload, it picks the latest entry at or before the current local time, or the previous day's last entry if the first time has not arrived. It ignores `frame` and does not rewrite the settings. If the timetable is missing or unusable, the load fails and the last working wallpaper stays visible. Time passing does not trigger a reload by itself; use a manual refresh or the [optional timer](#wallpaper-scheduling).

### Crossfades

A positive `fade` blends an already displayed wallpaper into a new file or frame on that output. Each wallpaper keeps its scaling, and letterbox bars fade with the image. An output's first wallpaper, or a replacement with `fade: 0`, appears without a fade.

If another replacement is ready while a fade is running, only the latest pending replacement can apply after the current fade. It stays `pending` until adopted, which can outlast the chooser's wait. `applied` and sequential frame saves do not wait for that replacement's own fade to finish.

## Restore or reload wallpapers

On startup the plugin loads entries for connected outputs. After editing the settings file, reload one output or all connected outputs:

```sh
hyprctl hyprheic reload DP-1  # Or omit DP-1 to reload all outputs.
```

`reload` returns `queued <generation>:<sequence>`. Set `request_id` to the entire token after `queued ` and check it with `hyprctl hyprheic status "$request_id"`. The token expires when the plugin unloads. `applied` means the plugin updated its texture and requested a repaint, not that a frame has already been presented. For a single-output request, the output name and exact applied path follow `applied` on separate lines. Other statuses include `pending`, `failed` (with a diagnostic), `superseded`, and `unknown`. For a custom output literally named `--`, run `hyprctl hyprheic 'reload --'` so `hyprctl` doesn't consume the name as an option separator.

`hyprctl hyprheic refresh` checks only connected, independent `time` outputs. It skips unchanged stills without replacing their textures or restarting a fade, and leaves other modes and saved selections alone. Like `reload`, it returns a queue token for `hyprheic status`, or `busy` if a previous refresh is still pending. `refreshed` means the check finished without errors, including when no replacement was needed; it does not mean a new frame has been presented. If an output fails, the status reports the failure even if another output updated successfully.

## Inspect a HEIC file

With the inspector installed via [CMake](install.md#cmake) or [Nix](install.md#nix) and on your `PATH`:

```sh
heic-inspect /path/to/wallpaper.heic
```

The tool decodes only the primary image to RGBA8 and prints its item ID, dimensions, row stride, source depth and alpha, color profiles, and metadata block types and sizes after closing the file. It does not print raw pixels or metadata, export an image, or need a running compositor.

If the primary image has an Apple `h24` timetable, the summary shows the local times and corresponding HEIF item IDs in time order. Those IDs are not public `frame` indices. An unusable timetable is reported without failing inspection of an otherwise decodable image. `h24` currently requires the order of the top-level stills in the HEIC item-info box to match ascending item-ID order. If those orders disagree, the inspector reports an ambiguous schedule instead of guessing. This does not change public frame numbering.

## Wallpaper scheduling

The optional systemd **user** timer runs a one-shot once a minute. It targets one explicitly selected Hyprland session, then lets the plugin resolve each connected `time` output's own `h24` timetable. Missed transitions are not replayed; the next check uses the current local time. The timer does not start a daemon or enable itself.

[Install the units](install.md#install-the-optional-scheduler) first. In a terminal **inside the intended Hyprland session**, with hyprheic loaded and at least one `progress: "time"` selection, register that session and run the one-shot before enabling the timer:

```sh
if test -n "${HYPRLAND_INSTANCE_SIGNATURE:-}"; then
  systemctl --user set-environment "HYPRHEIC_INSTANCE_SIGNATURE=$HYPRLAND_INSTANCE_SIGNATURE" &&
  systemctl --user daemon-reload &&
  systemctl --user start hyprheic-refresh.service
fi
```

Run `journalctl --user -u hyprheic-refresh.service -n 20 --no-pager` and look for `scheduled refresh completed`. Check the affected wallpaper as well: completion includes an unchanged check and does not confirm pixels were presented. The service does not fall back when the selected session ends. Register again after a compositor restart; if automating registration at login, do it only in the intended desktop, not a nested instance. The user manager holds one target per user.

After verifying the one-shot, opt in with `systemctl --user enable --now hyprheic-refresh.timer`. Check the next trigger with `systemctl --user list-timers hyprheic-refresh.timer`. To stop scheduling, use `systemctl --user disable --now hyprheic-refresh.timer` and optionally clear the saved session target using `systemctl --user unset-environment HYPRHEIC_INSTANCE_SIGNATURE`.

## Troubleshooting and limits

- **The wallpaper did not change:** Check the request status and run `hyprctl rollinglog -f`, looking for `hyprheic:`. At startup and on reload, a native Hyprland toast reports unreadable or invalid settings, a wallpaper load or render failure, or a failure to save the next sequential frame. A shared settings failure shows one toast per reload; output-specific failures name the output. A cursor-save warning does not undo the wallpaper or change the request's `applied` status.
- **The request shows `applied` but the background is hidden:** Hyprland's `render:xp_mode` skips the wallpaper pass on normal workspaces. Leave it disabled to see the wallpaper there. A mirrored output shares the source's wallpaper; when it becomes independent again, the plugin reads its own saved entry afresh.
- **A file fails to load:** Wallpaper decoding limits each image to 33,554,432 pixels (128 MiB for the packed RGBA upload buffer, not a cap on total decoder memory). Failed replacements keep the last working wallpaper.
- **Restore the normal background:** Remove the selection and reload all outputs. Unloading the plugin also removes its drawing without reconfiguring the existing wallpaper provider.
- **Avoid a slow unload:** File I/O and decoding run on a background thread during normal use. Unloading discards unapplied updates but waits for an active load or a config write for an already applied frame. A slow or stuck operation can delay Hyprland during unload or shutdown. For a manual unload, let any pending reload finish first.
