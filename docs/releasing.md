# Releasing hyprheic

Publish a source release. GitHub supplies the ZIP and tarball for the tag. Point users to the [installation guide](install.md) rather than attaching a plugin binary tied to one Hyprland build.

## After the GitHub repository is set up

1. Check [CI](../.github/workflows/ci.yml) on the release candidate: Nix builds, CTest, the hyprpm build, and clang-tidy. CI runs on pull requests, pushes to `master` and `v*` tags, and manual dispatch. Update the push filter if the default branch changes.
2. Check that `CMakeLists.txt` and `flake.nix` agree on the version. Run the [live smoke test](development.md#live-smoke-test) on the Hyprland build you'll list as tested; CI doesn't load the plugin or enable the timer.
3. Tag the tested commit. The commands below use `v0.1.0`; replace `TESTED_COMMIT_SHA` with the full SHA. If tagging or pushing fails, check the tag before proceeding.

   ```sh
   release_commit='TESTED_COMMIT_SHA'
   git tag -a v0.1.0 "$release_commit" -m 'hyprheic v0.1.0' &&
   git push --no-follow-tags origin refs/tags/v0.1.0
   ```

4. Run [Draft release](../.github/workflows/release.yml) from the default branch. It checks the tag against both version declarations and runs CI on the tagged commit before creating a draft. Keep the tag on that commit while it runs. No repository secrets are needed.

   ```sh
   gh workflow run release.yml --ref master -f tag=v0.1.0
   ```

5. After the run succeeds, check the draft:

   ```sh
   gh release view v0.1.0 --json tagName,isDraft,url
   ```

   Use the [changelog](../CHANGELOG.md) for release notes. Include the Hyprland build you tested and link to [installation and compatibility](install.md#compatibility). Publish the draft manually once you've reviewed it.
