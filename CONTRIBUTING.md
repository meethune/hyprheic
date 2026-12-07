# Contributing to hyprheic

Use the GitHub bug or feature template for public reports. Search existing issues first. See [SECURITY.md](SECURITY.md) for suspected vulnerabilities and the [Code of Conduct](CODE_OF_CONDUCT.md) for community expectations.

## Build and test

- Follow the [development conventions](AGENTS.md) and the [build and test guide](docs/development.md#build-and-test). Build against the exact target Hyprland SDK using a compatible compiler and C++ standard library.
- Use the shared CMake build and run CTest for plugin changes. Configure with `-DHYPRHEIC_BUILD_SELECTOR=ON` for changes involving the selector. Run [the full clang-tidy workflow](docs/development.md#static-analysis) for C++ changes and address emitted diagnostics, including advisory warnings.
- Use generated or redistributable fixtures. Document how a new fixture was made and what it exercises in [the fixture notes](tests/fixtures/README.md). Do not include private wallpaper samples or logs with sensitive data.
- For rendering or desktop integration changes, distinguish headless test results from what you observed in a live session on the matching compositor. Do not enable the wallpaper timer as part of a build or test.

## Open a pull request

Describe the problem and the change, link any related issue, and report what you tested and what you did not test. Keep changes focused. Update the [usage guide](docs/usage.md) for behavior and configuration changes, and the [installation guide](docs/install.md) when install commands change. Use the [release checklist](docs/releasing.md) for maintainer release tasks.
