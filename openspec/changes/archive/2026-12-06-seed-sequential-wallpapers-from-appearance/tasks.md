# Tasks

## 1. Appearance inputs

- [x] 1.1 Read `apr` and `h24.ap` using the bounded primary-XMP/plist path and resolve a requested appearance through the checked authored order. Test both formats, a non-first primary, `h24.ap` without a usable `ti`, and unavailable, invalid, conflicting, or ambiguous mappings. Confirm the existing `h24` timetable and public frame-order tests still pass.
- [x] 1.2 Add a bounded session Settings portal lookup for `org.freedesktop.appearance` / `color-scheme` on the worker. Use a private test bus and fake Settings service to verify dark, light, no preference, unexpected or malformed replies, missing service, and timeout. Verify the plugin builds with the selector disabled, without adding a GTK dependency.

## 2. Sequential cursor and selection

- [x] 2.1 Preserve the distinction between an omitted `frame` and a present value through config reads and the locked compare-before-write. Update picker saves to omit it for a different sequential path and preserve its presence or absence for the same path. Test explicit zero, present invalid values, other modes, and preservation of unrelated output entries.
- [x] 2.2 Seed a new sequential run from the mapped public index and otherwise keep the numeric fallback. Test startup and reload under both preferences, explicit and wrapped zero, continuation after a preference change, and cursor persistence only after adoption. Verify that failed and superseded seeds do not write the cursor and that other progression modes stay unchanged. Document how to reseed by omitting `frame`.

## 3. Integration verification

- [x] 3.1 Build with the selector against the exact target Hyprland SDK, run full CTest and the README's clang-tidy workflow, and verify the Nix build path. On `rednix`, use prebuilt dependencies unless the operator explicitly authorizes a specific dependency build.
- [x] 3.2 With approval, use an isolated target compositor and private Settings service to confirm the first visible frame, saved next public index, continuation, and fallback. Verify cleanup and an unchanged active desktop; do not install or enable a timer.
