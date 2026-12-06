# Design

## Context

See `proposal.md` for motivation. The project already depends on libheif, but the plugin currently only performs ABI validation and registration. The local reference decoder successfully read the tiled sample with libheif 1.23.6 and libde265. `AGENTS.md` keeps decoding and file I/O out of synchronous compositor callbacks.

## Goals / Non-Goals

**Goals:** Give future wallpaper code one synchronous, independently testable decoder with explicit ownership, and expose its result through a developer inspection command.

**Non-Goals:** No dispatcher or runtime plugin changes, image export, color management, interpretation of Exif/XMP, alternate frame selection, or scheduling.

## Decisions

1. **Keep the decoder independent of Hyprland.** Accept a filesystem path and return either a move-only result or an error with operation context. Provide a read-only view of the interleaved pixel plane, its dimensions and stride, and owned metadata. The CLI calls that same decoder, then prints the result after the call returns; it is not installed with the plugin. A plugin command would make simple decoder checks depend on compositor state and would introduce runtime work before a consumer exists.
2. **Use libheif's primary-image path.** Open with `heif_context_read_from_file`, query the primary ID and top-level count, acquire the primary handle, and use `heif_decode_image` for interleaved RGBA8 with geometric transformations enabled. The count is informational; do not iterate through other images or implement grid assembly. RGBA8 gives the first consumer a single predictable layout; retain source bit depth separately and do not imply high-bit-depth preservation or profile conversion.
3. **Keep one decoded allocation.** Own the `heif_image` in the result with its matching deleter; scope the context and image handle to the decode call. Metadata strings are copied immediately because libheif can invalidate them on subsequent calls. Copy metadata payloads and represent embedded ICC/NCLX profile data separately from metadata blocks. Use the decoded plane width, height and returned stride, not the handle dimensions, to bound access. Validate dimensions, plane pointer and stride and use checked arithmetic before exposing views. This avoids a second full-size pixel allocation and prevents views from borrowing container memory.
4. **Treat inspection as a summary, not a metadata parser.** Report metadata type, MIME content type when present, and length; identify the sample XMP by its RDF/XML content type. Keep payloads as bytes, including Exif's container representation. Check libheif results at each stage and return an actionable read, metadata or decode diagnostic; the CLI prints errors to stderr and returns nonzero.

## Risks / Trade-offs

- Untrusted or large inputs → Keep libheif limits enabled, validate counts and sizes before allocating application-owned buffers, and escape control characters in terminal diagnostics and summary fields. Do not add parallel decoding or secondary frame buffering.
- Header presence does not establish runtime codec availability → Verify the chosen public APIs and the HEVC decoder on the native and locked Nix environments. Test a real decode, not just a link or decoder-list probe. On `rednix`, stop before any dependency source build and report a missing prebuilt codec rather than changing the package pin or provisioning alternatives.
- A large local sample is not a portable fixture → Keep `images/Tech_Factory.heic` untracked and outside Nix sources. Use a small redistributable or project-generated HEIC fixture for repeatable tests without adding an encoder to the build, and verify the full sample separately.

## Migration Plan

None. The decoder and inspection command are developer-facing additions; the installed plugin and existing ABI tests retain their behavior.
