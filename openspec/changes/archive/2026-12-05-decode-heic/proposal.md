# Proposal

## Why

The plugin can load, but it cannot yet read its wallpaper format. Verify HEIC decoding and metadata ownership outside Hyprland before adding rendering or scheduling.

## What Changes

- Add a reusable libheif decoder that loads the primary image from a local HEIC file and returns decoded pixels and associated metadata usable after the input is closed.
- Add a developer command-line tool that prints image and metadata information without dumping raw payloads or exporting images.
- Verify with `images/Tech_Factory.heic`, which contains five tiled images and XMP metadata on the primary item. Keep the untracked sample optional for local verification.
- Leave compositor integration, secondary image decoding, metadata interpretation, and wallpaper scheduling out of scope.

## Capabilities

### New Capabilities

- `heic-decoding`: Decode the primary image and retain its metadata after releasing the source; expose a headless way to inspect the result.

### Modified Capabilities

## Impact

C++ decoder, CMake developer/test targets, automated tests, and README instructions. Reuse the existing libheif dependency and require an available HEVC decoder at runtime. No change to the plugin ABI guard or installed plugin interface.
