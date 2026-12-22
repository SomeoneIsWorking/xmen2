#!/usr/bin/env python3
"""RecompLauncher's `recomplauncher.json`: staged into every package, and checked against the port.

The packagers call `stage`. `--check TEST_SETTINGS` feeds every value the launcher can write into
x2native.conf to the port's own settings parser (test_settings), one file per value.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent.parent
NAME = "recomplauncher.json"
SOURCE = ROOT / NAME


def stage(folder: Path) -> None:
    """Copy the launcher's file to the top of a package folder."""
    shutil.copy2(SOURCE, folder / NAME)


def written_values(manifest: dict) -> list[tuple[str, str]]:
    values = [pair for entry in manifest["config"]
              for part in ("new", "ensure", "always")
              for pair in entry.get(part, {}).items()]
    for setting in manifest["settings"]:
        values += setting.get("defaults", {}).items()
        for choice in setting["choices"]:
            values += choice["set"].items()
    return sorted(set(values))


def check(test_settings: str) -> int:
    manifest = json.loads(SOURCE.read_text(encoding="utf-8"))
    readme = (ROOT / "README.md").read_text(encoding="utf-8")
    for dump in manifest["inputs"][0]["dumps"]:
        row = f"| {dump['name']} | {dump['size']:,} | `{dump['crc32'].upper()}` |"
        if row not in readme:
            print(f"README.md does not list this accepted game file: {row}")
            return 1
    values = written_values(manifest)
    with tempfile.TemporaryDirectory(prefix="xmen2-launcher-") as raw:
        conf = Path(raw) / "x2native.conf"
        for key, value in values:
            conf.write_text(f"{key}={value}\n", encoding="utf-8")
            result = subprocess.run([test_settings, str(conf)], text=True,
                                    capture_output=True, check=False)
            if result.returncode != 0:
                print(f"{SOURCE.name}: {key}={value} is refused: {result.stdout.strip()}")
                return 1
    print(f"{SOURCE.name}: the port takes all {len(values)} values the launcher can write")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", required=True, metavar="TEST_SETTINGS")
    return check(parser.parse_args().check)


if __name__ == "__main__":
    sys.exit(main())
