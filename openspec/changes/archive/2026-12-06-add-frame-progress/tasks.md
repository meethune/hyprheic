# Tasks

## 1. Read and preserve the setting

- [x] 1.1 Add `progress` to per-output config. Verify that omitted settings and legacy path strings default to `static`, an invalid static `frame` falls back to `0`, and the picker's saves preserve `progress` and the existing rules for same-path and new-path selections.

## 2. Choose a frame at load time

- [x] 2.1 Select the frame using the opened HEIC's existing still-image order. With the two-frame fixture, verify static selection and out-of-range fallback, and use deterministic random inputs to verify that either frame can be picked without changing the config. Keep the inspector and explicit-index decoder tests passing.
- [x] 2.2 After successful sequential application, save the next index back to `frame` using the existing atomic update. With `primary.heic`, verify white → black → white and saved values `1 → 0 → 1`, including a fresh loader reading the saved index. Verify failed or superseded loads do not advance it and the write skips an entry already changed at the locked reread. Document the three modes, the reload check, and when to save manual edits in the README.

## 3. Integration

- [x] 3.1 Build against the target Hyprland SDK with the selector enabled and run the full CTest suite. Verify the displayed frames and saved indices with the two-frame fixture on the target compositor in an isolated config, with approval for live testing.
