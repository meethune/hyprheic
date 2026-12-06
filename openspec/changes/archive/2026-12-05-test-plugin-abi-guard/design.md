# Design

## Context

The plugin is a shared module. Its initialization entry point calls a host-provided ABI hash function; the existing export test only checks symbol presence.

## Goals / Non-Goals

- **Goal:** Exercise the built module's actual entry point under CTest using the same SDK and compiler as the module.
- **Non-goal:** Start a compositor, certify an entire Hyprland session, or alter plugin behavior to make it testable.

## Decisions

- Load the real module with `dlopen` and resolve its initialization entry point with `dlsym`. Compile a small test executable against the same Hyprland SDK. Export the host ABI hash function and test-only definitions for the logger and color constructors required by the SDK's inline globals. Link the real Hyprutils library for the logger member. This tests the shipped module rather than recompiling `src/main.cpp` separately or extracting the comparison into a test-only path.
- Run the matching and mismatched cases as separate CTest cases against the module path supplied by CMake at build time, not an arbitrary command-line path. The matching hash comes from the SDK used to compile the test; the mismatched case supplies a distinct value. Explicit checks report failures in Release builds instead of relying on `assert`.
- Register the test only when `BUILD_TESTING` is enabled and keep the existing export test. The harness is not installed or required by `hyprpm` builds with tests disabled.

## Risks / Trade-offs

- The test substitutes the host hash function and the two constructors required to initialize the SDK's inline globals. Those objects are not used in the ABI decision. A live load/unload smoke test remains separate.
- A linker or symbol-resolution error could otherwise look like a successful rejection. Report loader failures explicitly and require the expected rebuild diagnostic in the mismatch case.
