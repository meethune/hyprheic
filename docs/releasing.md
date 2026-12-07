# Releasing hyprheic

Release source, not a generic `libhyprheic.so`. The module must be built against the exact Hyprland build and a compatible compiler and C++ standard library. Users can build with [hyprpm, Nix, or CMake](install.md). GitHub provides the source ZIP and tarball for the release tag.

## After the GitHub repository is set up

1. Push the default branch with [CI](../.github/workflows/ci.yml) and check the results on the release candidate. CI builds both Nix outputs and runs CTest; a second job builds the `hyprpm.toml` target and runs the full clang-tidy suite. CI runs on pull requests, pushes to `master` and `v*` tags, and manual dispatch. If the default branch changes, update the push filter.
2. Check that the release number agrees with `CMakeLists.txt` and `flake.nix` (both `0.1.0` for the first release). Run the [live plugin smoke test](development.md#live-smoke-test) against the exact Hyprland build you intend to list as tested. CI does not load the plugin or enable the scheduler.
3. Tag the tested commit and push only that tag. Replace `TESTED_COMMIT_SHA` with the full verified commit SHA. If tagging or pushing fails, stop; do not release an existing tag without checking what it points to.

   ```sh
   release_commit='TESTED_COMMIT_SHA'
   git tag -a v0.1.0 "$release_commit" -m 'hyprheic v0.1.0' &&
   git push --no-follow-tags origin refs/tags/v0.1.0
   ```

4. From the default branch, dispatch [Draft release](../.github/workflows/release.yml). It verifies the existing tag and both version declarations, runs CI against the exact tagged commit, and creates a draft only if the checks pass. Keep the tag fixed while the workflow runs. No repository secrets are needed; only the draft job can write releases.

   ```sh
   gh workflow run release.yml --ref master -f tag=v0.1.0
   ```

5. After that run succeeds, check `gh release view v0.1.0 --json tagName,isDraft,url`. Use the [changelog](../CHANGELOG.md) for the user-facing highlights. Include the tested Hyprland build, the exact-build ABI requirement, and a pointer to the packaging instructions. Review the draft and publish manually when ready.
