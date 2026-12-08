# Releasing hyprheic

Publish a source release. GitHub supplies the ZIP and tarball for the tag. Point users to the [installation guide](install.md) rather than attaching a plugin binary tied to one Hyprland build.

## Release checklist

1. Put the release notes under a versioned heading in [CHANGELOG.md](../CHANGELOG.md) before selecting the candidate commit. Check [CI](../.github/workflows/ci.yml) on that commit: Nix builds, CTest, the hyprpm build, and clang-tidy. CI runs on pull requests, pushes to `master` and `v*` tags, and manual dispatch. Update the push filter if the default branch changes.
2. Check that the candidate's root `VERSION` file contains the intended `MAJOR.MINOR.PATCH` version, without the `v` prefix. Run the [live smoke test](development.md#live-smoke-test) on the Hyprland build you'll list as tested; CI doesn't load the plugin or enable the timer.
3. Tag the tested commit. Replace `TESTED_COMMIT_SHA` with the full SHA and use the same shell for the remaining commands. If tagging or pushing fails, check the tag before proceeding.

   ```sh
   release_commit='TESTED_COMMIT_SHA'
   release_tag="v$(git show "${release_commit}:VERSION")" &&
   python3 scripts/check-release.py "$release_tag" "$release_commit" &&
   git tag -a "$release_tag" "$release_commit" -m "hyprheic $release_tag" &&
   git push --no-follow-tags origin "refs/tags/$release_tag"
   ```

4. Run [Draft release](../.github/workflows/release.yml) from the default branch. It checks the tag against `VERSION` at the tagged commit and runs CI on that commit before creating a draft. Keep the tag on that commit while it runs. No repository secrets are needed.

   ```sh
   gh workflow run release.yml --ref master -f tag="$release_tag"
   ```

5. After the run succeeds, check the draft:

   ```sh
   gh release view "$release_tag" --json tagName,isDraft,url
   ```

   Use the [changelog](../CHANGELOG.md) for release notes. Include the Hyprland build you tested and link to [installation and compatibility](install.md#compatibility). Publish the draft manually once you've reviewed it.
