#!/usr/bin/env python3
"""A phone's copy is updated only by a newer APK under its own certificate."""

from pathlib import Path
import sys
import tempfile
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))

import android_update_device as update


def outcome(installed_key: str, installed_code: int, release_code: int) -> tuple[str, str]:
    """What comes of a release under the release key: (file, key) or a refusal."""
    keys: dict[str, str] = {"installed.apk": installed_key, "release.apk": "release"}
    codes = {"installed.apk": installed_code, "release.apk": release_code,
             "update.apk": release_code}

    def sign(_apk: Path, output: Path) -> None:
        keys[output.name] = "debug"

    with (tempfile.TemporaryDirectory() as directory,
          patch.object(update, "signer_digest", lambda apk: keys[apk.name]),
          patch.object(update, "apk_version_code", lambda apk: codes[apk.name]),
          patch.object(update, "sign_with_debug_key", sign)):
        work = Path(directory)
        try:
            chosen = update.matching_update(Path("release.apk"),
                                            work / "installed.apk", work)
        except SystemExit as refusal:
            return "refused", str(refusal)
        return chosen.name, keys[chosen.name]


def main() -> int:
    assert outcome("release", 50, 51) == ("release.apk", "release")
    assert outcome("debug", 50, 51) == ("update.apk", "debug")
    verdict, reason = outcome("someone else", 50, 51)
    assert verdict == "refused" and "neither the release key" in reason
    for installed in (51, 52):
        verdict, reason = outcome("debug", installed, 51)
        assert verdict == "refused" and "not newer" in reason
    print("android update: signs to match, refuses a foreign key or an older version")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
