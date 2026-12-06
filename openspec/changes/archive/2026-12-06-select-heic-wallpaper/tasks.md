# Tasks

## 1. Check dependencies and expose the inspector

- [x] 1.1 Check the GTK 4, GIO, JSON-GLib, and libheif development dependencies against the target toolchains. On `rednix`, dry-run the exact locked build once packaged and confirm its plan compiles only `hyprheic`; report missing or incompatible dependencies before installing, changing pins, or attempting a workaround.
- [x] 1.2 Build and install `heic-inspect` independently of `BUILD_TESTING` in the tools configuration. Verify a staging install with testing off runs the inspector on a synthetic HEIC and the explicit plugin-only build works without GUI SDKs.

## 2. Add the selector and persistence

- [x] 2.1 Open one HEIC through the desktop FileChooser portal and snapshot the originating Hyprland instance's focused output on acceptance. Add headless tests of response handling, cancellation, escaped local paths, and missing or ambiguous focus, including that the snapshot precedes inspection.
- [x] 2.2 Invoke the inspector with one path argument and show its output in the GTK text window. Test success and error handling with a synthetic HEIC and an invalid file; verify no failed invocation can reach the save operation.
- [x] 2.3 Write the XDG selection map after a successful inspection and show save status in the result window. Test monitor replacement, preservation of other entries under concurrent updates, XDG overrides, and non-destructive read/write failures. Document the file format and location in the README.

## 3. Package and verify the workflow

- [x] 3.1 Package the helper and inspector together for Nix and the shared CMake install; leave `hyprpm` module-only. Verify the installed layout resolves the bundled inspector and the plugin still passes its existing ABI tests without GTK or JSON-GLib dependencies. Document the opt-in Lua bind, portal requirement, and install paths.
- [x] 3.2 Run the existing and new CTest suites, then with approval exercise success, cancel, and invalid-file paths through the configured desktop portal in a Hyprland session using temporary config. Verify focus capture with two outputs and verify that only the text result appears and that no wallpaper, plugin state, or user config outside the temporary selection file changes.
