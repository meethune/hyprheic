# Tasks

## 1. Time-only refresh

- [x] 1.1 Add a dedicated refresh request using the existing output enumeration and worker. Use one settings read and one local-time sample per tick. Add loader tests for different timetables, mixed progression modes, unset selections, disconnected/mirrored outputs, and one failing timetable alongside a successful one. Verify that a timer tick does not supersede explicit loads, change saved settings, or apply stale work after an output changes.
- [x] 1.2 Detect an unchanged effective wallpaper against the adopted output state and keep the existing upload and fade path for changes. Test repeated refreshes during and after a fade, a different or replaced source with the same item number, a scaling change, an output with no adopted wallpaper, and unchanged manual reload behavior. Document the refresh request and its completion semantics.

## 2. User units and setup

- [x] 2.1 Implement the bounded one-shot against the explicitly handed-off instance signature and exact refresh request token. Test with a controlled IPC stub: intended instance, missing or stale target, unavailable plugin, a queued request followed by completion, invalid or failed replies, and a deadline. Verify no fallback to another instance and no success claim for a queued reply alone.
- [x] 2.2 Package the opt-in service and timer and update the README's scheduling section with session registration, manual one-shot verification, explicit enablement, and disablement. Verify unit syntax and cadence without starting the units, the commands resolve from staged CMake and Nix outputs, and packaging does not activate the timer. Keep the scheduling path independent of the GTK picker.

## 3. Integration verification

- [x] 3.1 Build against the exact target Hyprland SDK and run full CTest, the README's full clang-tidy workflow, and strict OpenSpec validation. Check the Nix package's build plan on `rednix`; only `hyprheic` may compile without additional approval.
- [x] 3.2 With approval, exercise the one-shot against an isolated matching Hyprland session without installing or enabling the timer during testing. Verify the expected pixels with two independent time outputs whose timetables differ, then with a time output beside a sequential output whose displayed still and saved cursor do not change. Check an unchanged repeat and a partial failure, verify the intended instance received the request, and confirm cleanup and an unchanged active desktop. Use an injected clock for exact boundary tests rather than changing the host clock.

Live verification on `rednix` used the packaged one-shot and plugin against the matching Hyprland 0.57.2 build in a nested session. At 07:07 in the isolated timezone, the 06:30 output switched from black to white and the 08:00 output stayed black. An unchanged repeat kept both captures stable. A time refresh left the sequential display white and its next frame at `1`. An invalid timetable returned exit `1` for that output while retaining its wallpaper and allowing the other output to update. The settings were unchanged by the one-shot. The test removed the nested compositor, headless output, and staging; the active desktop's plugin list and monitor layout were unchanged. Neither user unit was installed or activated.
