#!/usr/bin/env python3
"""A phone's copy is updated only by a newer APK under its own certificate,
and only after its saves were copied whole."""

import hashlib
from pathlib import Path
import subprocess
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


class SavesDevice(update.Device):
    """A device holding `files`, whose pull delivers `delivered`."""

    def __init__(self, files: dict[str, bytes],
                 delivered: dict[str, bytes] | None) -> None:
        super().__init__("test")
        self.files = files
        self.delivered = delivered

    def adb(self, *arguments: str, check: bool = True) -> str:
        if arguments[0] == "shell":
            return "\n".join(f"{hashlib.sha256(data).hexdigest()}  ./{name}"
                             for name, data in self.files.items())
        assert arguments[0] == "pull"
        if self.delivered is None:
            raise subprocess.CalledProcessError(1, "adb", stderr="device offline")
        for name, data in self.delivered.items():
            path = Path(arguments[-1]) / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        return ""


def backup(files: dict[str, bytes], delivered: dict[str, bytes] | None) -> str:
    with tempfile.TemporaryDirectory() as directory:
        try:
            return str(update.back_up_saves(SavesDevice(files, delivered),
                                            "/saves", Path(directory) / "copy"))
        except SystemExit as refusal:
            return str(refusal)


def check_backup() -> None:
    saves = {"X-Men Legends 2/Save/autosave3.save": b"new", "x2native.conf": b"c"}
    assert backup(saves, saves) == "2"
    assert "device offline" in backup(saves, None)
    assert "autosave3.save" in backup(saves, {"x2native.conf": b"c"})
    assert "autosave3.save" in backup(
        saves, {**saves, "X-Men Legends 2/Save/autosave3.save": b"old"})
    assert "no saves" in backup({"x2native.conf": b"c"}, {"x2native.conf": b"c"})


def main() -> int:
    assert outcome("release", 50, 51) == ("release.apk", "release")
    assert outcome("debug", 50, 51) == ("update.apk", "debug")
    verdict, reason = outcome("someone else", 50, 51)
    assert verdict == "refused" and "neither the release key" in reason
    for installed in (51, 52):
        verdict, reason = outcome("debug", installed, 51)
        assert verdict == "refused" and "not newer" in reason
    check_backup()
    print("android update: signs to match, refuses a foreign key, an older "
          "version or an incomplete copy of the saves")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
