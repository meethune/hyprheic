# Tasks

## 1. Decoder

- [x] 1.1 Verify the public libheif interfaces for primary items, RGBA8 plane geometry, profile and metadata reads, and object release against the native and locked Nix SDKs; record any missing API or prebuilt codec before changing dependencies.
- [x] 1.2 Add a small project-generated or redistributable HEIC fixture with known pixels and metadata, document provenance, and use it in a headless CTest that reads the result after the input is closed.
- [x] 1.3 Implement the reusable decoder and its ownership and size checks; pass pixel, optional metadata, retained payload and profile checks, and missing/malformed-input tests without changing compositor entry points.

## 2. Inspection command

- [x] 2.1 Build a standalone, non-installed inspection command against the same decoder; test successful summary fields, missing and malformed input diagnostics, and unavailable-HEVC handling (by a controlled unavailable-codec test if needed).
- [x] 2.2 Document the invocation and scope in `README.md`; run the documented command with `images/Tech_Factory.heic` and verify the expected primary image and metadata summary without adding the sample to Git or Nix inputs.

## 3. Integration verification

- [x] 3.1 Run the native CTest suite and verify the plugin-only `BUILD_TESTING=OFF` path still works. On `rednix`, confirm the dry run compiles no dependencies before building the flake and running a real HEIC decode in its checks; verify the installed plugin path and remove temporary remote staging.
