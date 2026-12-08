"""Check a release tag against the VERSION file at that commit."""

import re
import subprocess
import sys


def main(tag, commit):
    if not re.fullmatch(r"v(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)\.(?:0|[1-9][0-9]*)", tag):
        raise SystemExit("Expected a stable release tag of the form vMAJOR.MINOR.PATCH")
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise SystemExit("Expected a full Git commit SHA")

    version = subprocess.check_output(["git", "show", f"{commit}:VERSION"], text=True).strip()
    if version != tag[1:]:
        raise SystemExit(f"Version mismatch: tag={tag}, VERSION={version}")
    print(f"Verified release version {tag} at {commit}")


if __name__ == "__main__":
    main(*sys.argv[1:])
