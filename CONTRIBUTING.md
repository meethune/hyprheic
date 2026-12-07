# Contributing to hyprheic

Check existing issues first. If you don't find a match, open a bug report or feature request using the GitHub forms. Report suspected vulnerabilities [privately](SECURITY.md). The [code of conduct](CODE_OF_CONDUCT.md) applies to project discussions.

## Build and test

Follow the [development guide](docs/development.md) for CTest, live checks, and clang-tidy. If your change affects rendering or desktop integration, say whether you tested it in a running Hyprland session and which build you used.

Use generated or redistributable test images and document them in the [fixture notes](tests/fixtures/README.md). Leave private wallpapers and sensitive logs out of the PR.

## Open a pull request

Describe what changed and why, link the issue if there is one, and list the checks you ran. Update the [usage guide](docs/usage.md) if behavior or settings change, or the [installation guide](docs/install.md) if setup changes. Maintainers can find tagging and publishing steps in the [release guide](docs/releasing.md).
