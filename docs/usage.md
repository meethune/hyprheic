# Use hyprheic

[Install and load hyprheic](install.md). You can set a wallpaper with the picker or edit the configuration directly. The [HEIC inspector](#inspect-a-heic-file) also works on its own.

## Select a wallpaper

Run `hyprheic-select` from your Hyprland session. To open the picker with **Super+Shift+B**, add this to `hyprland.lua`:

```lua
hl.bind("SUPER + SHIFT + B", hl.dsp.exec_cmd("hyprheic-select"))
```

Choose a file. The picker sets the wallpaper on whichever monitor is focused when you confirm the selection, not when you open the dialog. It saves the selection and asks the same Hyprland session to apply it.

The result window shows the `heic-inspect` summary, not a preview. It reports saving and applying separately: if the plugin isn't loaded or the wallpaper hasn't applied, a successful save is still available the next time the plugin loads. If the chooser won't open, check that your session has a [FileChooser backend](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.FileChooser.html), such as `xdg-desktop-portal-gtk`.

## Configure wallpapers

Create or edit `~/.config/hypr/hyprheic/selection.json`. If you set `XDG_CONFIG_HOME`, use that instead of `~/.config`. Use the Hyprland output name as the key and an absolute path to the file:

```json
{
  "DP-1": { "path": "/home/user/Pictures/Sky.heic", "scale": "zoom", "frame": 0 }
}
```

| Setting | What it does | Default |
| --- | --- | --- |
| `scale` | `zoom` crops to fill; `letterbox` fits the whole image with black bars. | `zoom` |
| `frame` | `0` is the primary still. Remaining top-level stills follow in ascending item ID order. | `0` in static mode; see [frame selection](#frame-selection) for other modes. |
| `progress` | Controls how the plugin chooses a still at each load. | `static` |
| `fade` | Crossfade duration, from `0` to `5000` milliseconds. | `0` (no fade) |

The picker changes the path without changing `scale`, `progress`, or `fade`. For a new path it clears `frame` in sequential mode and resets it to `0` in other modes. Choosing the same path preserves its settings. Other outputs are unaffected. Cancelling the dialog or a failed save leaves the previous file unchanged.

Wait for pending reloads or startup restoration to finish before saving a manual edit, or the plugin may overwrite it. [Reload the output](#restore-or-reload-wallpapers) after saving.

Older path-only entries still work with the defaults above. If you're downgrading to a picker that only reads path strings, back up the file and replace each settings object with its `path` value.

### Frame selection

`progress` controls frame selection on each load, not on each repaint:

- `static` uses the configured `frame`, falling back to `0` for a missing or invalid index. It does not update the config.
- `random` picks a random frame without updating the config. It can pick the same frame twice.
- `sequential` displays the saved `frame` (including `0`). After a successful load it saves the next index, wrapping to `0` after the last still. Failed or superseded loads don't advance it.
- `time` displays the still scheduled at or before the current local time. Before the first entry of the day, it uses yesterday's final entry. It ignores `frame` and leaves the config alone. If the file has no usable `h24` schedule, the previous wallpaper stays visible. Run [a refresh](#refresh-time-based-wallpapers) or enable the [timer](#wallpaper-scheduling) to update it as time passes.

If a sequential entry has no `frame`, hyprheic reads the desktop's light/dark preference from the Settings portal and looks for a matching still in Apple `apr` or `h24.ap` metadata. If there's no clear match, it starts at `0`. To start over using the current preference, remove `frame` after any pending load or save finishes, then reload. Changing the theme alone doesn't reload the wallpaper.

### Crossfades

A positive `fade` blends an already displayed wallpaper into a new file or frame on that output. Each wallpaper keeps its scaling, and letterbox bars fade with the image. An output's first wallpaper, or a replacement with `fade: 0`, appears without a fade.

If another replacement is ready while a fade is running, only the latest pending replacement can apply after the current fade. It stays `pending` until adopted, which can outlast the chooser's wait. `applied` and sequential frame saves do not wait for that replacement's own fade to finish.

## Restore or reload wallpapers

On startup the plugin loads entries for connected outputs. After editing the settings file, reload one output or all connected outputs:

```sh
hyprctl hyprheic reload DP-1  # Or omit DP-1 to reload all outputs.
```

`reload` returns `queued <generation>:<sequence>`. Pass the whole token after `queued ` to `status`. For example, if the reply is `queued 0123456789abcdef0123456789abcdef:4`:

```sh
hyprctl hyprheic status 0123456789abcdef0123456789abcdef:4
```

`applied` means the plugin updated the wallpaper and requested a repaint. For one output, the next two lines give its name and the file path. `pending` means it's still working; `failed` includes a diagnostic; `superseded` means a newer request took its place. An unrecognized token returns `unknown`. Tokens don't survive a plugin unload.

If your output is literally named `--`, use `hyprctl hyprheic 'reload --'` so `hyprctl` doesn't treat the name as an option separator.

### Refresh time-based wallpapers

```sh
hyprctl hyprheic refresh
```

This checks connected, non-mirrored outputs in `time` mode. It skips unchanged stills without restarting a fade and leaves other modes and saved settings alone. Check the queue token with `status`. A second refresh returns `busy` while one is pending. `refreshed` means all checks finished without errors, even if nothing changed. A failure on one output is reported even if another updated successfully. Neither `applied` nor `refreshed` confirms what is already on screen.

## Inspect a HEIC file

With the inspector installed via [CMake](install.md#cmake) or [Nix](install.md#nix) and on your `PATH`:

```sh
heic-inspect /path/to/wallpaper.heic
```

The inspector decodes the primary still to RGBA8 and prints its item ID, dimensions, row stride, source depth, alpha, color profiles, and metadata block types and sizes. It doesn't export the image or print raw pixels or metadata.

For an Apple `h24` schedule, it lists local times and HEIF item IDs. Those IDs aren't the `frame` numbers used in `selection.json`. An unusable schedule doesn't prevent inspection of the primary image. If the top-level stills in the HEIC item-info box aren't in ascending item ID order, the inspector reports the schedule as ambiguous; `frame` numbering is unchanged.

## Wallpaper scheduling

The optional systemd user timer runs a refresh once a minute for one Hyprland session. Each output follows its own `h24` schedule. After a missed refresh, the next run uses the current time rather than replaying missed changes.

[Install the units](install.md#install-the-optional-scheduler), load the plugin, and set `"progress": "time"` on an output. From a terminal **in the Hyprland session you want to refresh**, register that session and try a single refresh:

```sh
if test -n "${HYPRLAND_INSTANCE_SIGNATURE:-}"; then
  systemctl --user set-environment "HYPRHEIC_INSTANCE_SIGNATURE=$HYPRLAND_INSTANCE_SIGNATURE" &&
  systemctl --user daemon-reload &&
  systemctl --user start hyprheic-refresh.service
fi
```

Check the journal for `scheduled refresh completed` and look at the wallpaper. A successful refresh can leave the image unchanged.

```sh
journalctl --user -u hyprheic-refresh.service -n 20 --no-pager
```

When the refresh works, enable the timer and check its next run:

```sh
systemctl --user enable --now hyprheic-refresh.timer
systemctl --user list-timers hyprheic-refresh.timer
```

Register again after restarting Hyprland. The service won't switch to another session on its own. If you register automatically at login, do it only in the desktop you want to refresh, not from a nested session; the user manager keeps only one target.

To stop scheduled refreshes:

```sh
systemctl --user disable --now hyprheic-refresh.timer
```

To also clear the registered session, run `systemctl --user unset-environment HYPRHEIC_INSTANCE_SIGNATURE`.

## Troubleshooting and limits

- **The wallpaper did not change:** Check the request status and run `hyprctl rollinglog -f`, looking for `hyprheic:`. At startup and on reload, a native Hyprland toast reports unreadable or invalid settings, a wallpaper load or render failure, or a failure to save the next sequential frame. A shared settings failure shows one toast per reload; output-specific failures name the output. A cursor-save warning does not undo the wallpaper or change the request's `applied` status.
- **The request shows `applied` but the background is hidden:** Hyprland's `render:xp_mode` skips the wallpaper pass on normal workspaces. Leave it disabled to see the wallpaper there. A mirrored output shares the source's wallpaper; when it becomes independent again, the plugin reads its own saved entry afresh.
- **A file fails to load:** Wallpaper decoding limits each image to 33,554,432 pixels (128 MiB for the packed RGBA upload buffer, not a cap on total decoder memory). Failed replacements keep the last working wallpaper.
- **Restore the normal background:** Remove the selection and reload all outputs. Unloading the plugin also removes its drawing without reconfiguring the existing wallpaper provider.
- **Avoid a slow unload:** File I/O and decoding run on a background thread during normal use. Unloading discards unapplied updates but waits for an active load or a config write for an already applied frame. A slow or stuck operation can delay Hyprland during unload or shutdown. For a manual unload, let any pending reload finish first.
