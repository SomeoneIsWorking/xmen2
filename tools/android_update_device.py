#!/usr/bin/env python3
"""Update a phone's installed copy with a release APK, keeping its data.

Android takes an update only from the key the installed copy was signed with.
A copy first installed from a debug build carries this machine's debug key, so
the release APK is signed again with that key for it. The tool pulls the
installed APK, signs the release to match and refuses when the certificates
differ, when the game is running, or when the update is not newer. Before it
installs, it copies the saves folder here and compares every file; without a
complete copy it does not install. It never uninstalls.
"""

from __future__ import annotations

import argparse
from datetime import datetime
import hashlib
from pathlib import Path
import shlex
import shutil
import subprocess
import tempfile

from build_android import apk_version_code, apksigner_path, signer_digest


PACKAGE = "com.someoneisworking.xmen2"
DEBUG_KEYSTORE = Path.home() / ".android" / "debug.keystore"
DEVICE_SAVES = "/sdcard/Documents/X-Men Legends 2/saves"
BACKUPS = Path.home() / "Documents" / "xmen2-device-saves"


class Device:
    def __init__(self, serial: str) -> None:
        self.serial = serial

    def adb(self, *arguments: str, check: bool = True) -> str:
        return subprocess.run(
            ["adb", "-s", self.serial, *arguments],
            check=check, capture_output=True, text=True).stdout.strip()

    def installed_apk(self) -> str:
        """The device path of the installed APK."""
        paths = [line.removeprefix("package:") for line in
                 self.adb("shell", "pm", "path", PACKAGE,
                          check=False).splitlines()]
        if len(paths) != 1:
            raise SystemExit(f"{self.serial}: expected one installed APK of "
                             f"{PACKAGE}, found {len(paths)}")
        return paths[0]

    def running(self) -> bool:
        return bool(self.adb("shell", "pidof", PACKAGE, check=False))

    def file_hashes(self, folder: str) -> dict[str, str]:
        """SHA-256 of every file under `folder`, by its path in there."""
        listing = self.adb("shell", f"cd {shlex.quote(folder)} && "
                           "find . -type f -exec sha256sum {} +")
        return {name.removeprefix("./"): digest for digest, name in
                (line.split(maxsplit=1) for line in listing.splitlines())}


def back_up_saves(device: Device, folder: str, destination: Path) -> int:
    """Copy `folder` to `destination`; the number of files, or a refusal."""
    try:
        wanted = device.file_hashes(folder)
        if not any(name.endswith(".save") for name in wanted):
            raise SystemExit(f"no saves in {folder}; nothing was installed")
        destination.mkdir(parents=True)
        device.adb("pull", "-a", f"{folder}/.", str(destination))
    except (subprocess.CalledProcessError, OSError) as error:
        detail = getattr(error, "stderr", "") or error
        raise SystemExit(f"the saves could not be copied, so nothing was "
                         f"installed: {detail}") from error
    copied = {path.relative_to(destination).as_posix():
              hashlib.sha256(path.read_bytes()).hexdigest()
              for path in destination.rglob("*") if path.is_file()}
    wrong = sorted(name for name in wanted if copied.get(name) != wanted[name])
    if wrong:
        raise SystemExit("the copy of the saves differs, so nothing was "
                         f"installed: {', '.join(wrong)}")
    return len(wanted)


def sign_with_debug_key(apk: Path, output: Path) -> None:
    shutil.copyfile(apk, output)
    subprocess.run(
        [str(apksigner_path()), "sign", "--ks", str(DEBUG_KEYSTORE),
         "--ks-pass", "pass:android", "--ks-key-alias", "androiddebugkey",
         str(output)], check=True)


def matching_update(release: Path, installed: Path, work: Path) -> Path:
    """`release`, signed as `installed` is, or a refusal."""
    wanted = signer_digest(installed)
    if signer_digest(release) == wanted:
        update = release
    else:
        update = work / "update.apk"
        sign_with_debug_key(release, update)
        if signer_digest(update) != wanted:
            raise SystemExit(
                "the installed copy carries neither the release key nor this "
                "machine's debug key, so nothing here can update it")
    have, new = apk_version_code(installed), apk_version_code(update)
    if new <= have:
        raise SystemExit(f"version code {new} is not newer than the installed "
                         f"{have}")
    return update


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial", help="the device, as `adb devices` names it")
    parser.add_argument("apk", type=Path, help="the release APK")
    parser.add_argument("--check", action="store_true",
                        help="report whether it could be updated, and stop")
    parser.add_argument("--saves", default=DEVICE_SAVES,
                        help="the saves folder on the device")
    parser.add_argument("--backups", type=Path, default=BACKUPS,
                        help="where the copy of the saves goes")
    arguments = parser.parse_args()

    device = Device(arguments.serial)
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        installed = work / "installed.apk"
        device.adb("pull", device.installed_apk(), str(installed))
        update = matching_update(arguments.apk, installed, work)
        if device.running():
            raise SystemExit("the game is running there; close it first")
        if arguments.check:
            print("it can be updated")
            return
        copy = arguments.backups / datetime.now().strftime("%Y-%m-%d_%H%M%S")
        count = back_up_saves(device, arguments.saves, copy)
        print(f"copied and compared {count} files of saves to {copy}")
        if device.running():
            raise SystemExit("the game was started there; close it first")
        print(device.adb("install", "-r", str(update)))
        print(f"installed version code {apk_version_code(update)}")


if __name__ == "__main__":
    main()
