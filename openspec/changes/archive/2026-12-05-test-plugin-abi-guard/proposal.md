# Proposal

## Why

The current export check proves that the plugin entry points exist, but not that initialization accepts a compatible Hyprland build and rejects an incompatible one. Add automated coverage before building more behavior on top of plugin initialization.

## What Changes

- Add a compositor-free CTest that loads the built plugin and calls its initialization entry point.
- Check that a matching ABI hash returns plugin metadata and that a mismatch fails with the rebuild diagnostic.

## Capabilities

### New Capabilities

- `plugin-abi-validation`: Automated verification of the plugin ABI guard against matching and mismatched compositor build hashes.

### Modified Capabilities

None.

## Impact

- `tests/` and `CMakeLists.txt`: add and register the ABI guard test alongside the export check.
- No changes to production plugin behavior, packaging requirements, or compositor session state.
