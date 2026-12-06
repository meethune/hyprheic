# Development conventions

Follow the C++ style and code guidelines in Hyprland's [AGENTS.md](https://raw.githubusercontent.com/hyprwm/Hyprland/refs/heads/main/AGENTS.md). Keep the compositor integration small, use standard library facilities where practical, and keep decoding and disk I/O out of synchronous compositor callbacks.

For C++ changes, run the full [clang-tidy workflow](README.md#static-analysis) and address every diagnostic, including advisory warnings. Do not disable or demote checks to pass. Use a documented, check-specific exception only when the suggested fix would violate an external contract.

Use the shared CMake build for local development, `hyprpm`, and Nix. Build against the exact target Hyprland build and compatible compiler, as documented in the README. Run CTest for changes to the plugin; test runtime behavior separately against the target compositor. Do not install or enable a user timer during build or test.
