"""Exercise the hyprpm manifest from a fresh checkout with the Hyprland SDK."""

import pathlib
import subprocess
import tomllib


def main():
    manifest = tomllib.loads(pathlib.Path("hyprpm.toml").read_text())["hyprheic"]
    output = pathlib.Path(manifest["output"])
    for command in manifest["build"]:
        subprocess.run(command, shell=True, check=True)
    if not output.is_file() or output.stat().st_size == 0:
        raise SystemExit(f"Missing hyprpm build output: {output}")
    print(f"Verified hyprpm build output: {output}")


if __name__ == "__main__":
    main()
