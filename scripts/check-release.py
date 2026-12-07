"""Check a release tag against the version declarations at that commit."""

import re
import subprocess
import sys


def version_at(commit, path, pattern):
    text = subprocess.check_output(["git", "show", f"{commit}:{path}"], text=True)
    matches = re.findall(pattern, text, re.MULTILINE)
    if len(matches) != 1:
        raise SystemExit(f"Expected exactly one version declaration in {path} at {commit}")
    return matches[0]


def main(tag, commit):
    if not re.fullmatch(r"v(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)", tag):
        raise SystemExit("Expected a stable release tag of the form vMAJOR.MINOR.PATCH")
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise SystemExit("Expected a full Git commit SHA")

    cmake = version_at(commit, "CMakeLists.txt", r"^project\(hyprheic VERSION ([0-9.]+)\b")
    nix = version_at(commit, "flake.nix", r'^\s*pluginName = "hyprheic";\n\s*version = "([0-9.]+)";')
    if cmake != tag[1:] or nix != tag[1:]:
        raise SystemExit(f"Version mismatch: tag={tag}, CMake={cmake}, Nix={nix}")
    print(f"Verified release version {tag} at {commit}")


if __name__ == "__main__":
    main(*sys.argv[1:])
