#!/usr/bin/env python3
"""Finish a release whose packages the workflow has put on the draft.

    tools/release_finish.py 0.5.12 --step publish
    tools/release_finish.py 0.5.12 --step update

The draft is made, with its notes, before the tag is pushed. This waits for the
tag's workflow run, downloads its packages, checks that the desktop ones name
this version and take only the release keys, signs them for the updater
(shared/self-update, tools/release_signing.py; the key stays on this computer),
publishes the draft, and has the version before update itself to it from the
public page. Only that last step runs the game; `publish` needs no turn on the
computer, so players do not wait for one.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools"))

import bootstrap  # noqa: E402
from shared_dir import shared_dir  # noqa: E402

REPOSITORY = "SomeoneIsWorking/xmen2"
WORKFLOW = "release.yml"
LINUX = "X-Men-Legends-II-x86_64.AppImage"
WINDOWS = "X-Men-Legends-II-windows-x86_64.zip"
MACOS = "X-Men-Legends-II-macos-arm64.zip"
ANDROID = "X-Men-Legends-II-arm64-v8a.apk"
SUMS = "SHA256SUMS.txt"
UPDATED = {"linux-x86_64": LINUX, "windows-x86_64": WINDOWS, "macos-arm64": MACOS}
LIST = ("self-update.json", "self-update.json.minisig")


def refuse(message: str) -> None:
    raise SystemExit(f"release: {message}")


def run(command: list[str], cwd: Path = ROOT) -> None:
    print("+", " ".join(command), flush=True)
    if subprocess.run(command, cwd=cwd, check=False).returncode:
        refuse(f"failed: {' '.join(command)}")


def output(*command: str) -> str:
    return subprocess.run(command, cwd=ROOT, check=True, capture_output=True, text=True).stdout


def wait_for_packages(tag: str) -> None:
    while True:
        runs = json.loads(output("gh", "run", "list", "--repo", REPOSITORY, "--workflow", WORKFLOW,
                                 "--branch", tag, "--limit", "1", "--json",
                                 "databaseId,status,conclusion"))
        if runs and runs[0]["status"] == "completed":
            if runs[0]["conclusion"] != "success":
                refuse(f"run {runs[0]['databaseId']} ended: {runs[0]['conclusion']}")
            return
        time.sleep(30)


def download(tag: str, names: tuple[str, ...], folder: Path) -> None:
    folder.mkdir(parents=True, exist_ok=True)
    for name in names:
        run(["gh", "release", "download", tag, "--repo", REPOSITORY, "--pattern", name,
             "--clobber", "--dir", str(folder)])


def check_sums(folder: Path) -> None:
    listed = dict(reversed(line.split()) for line in (folder / SUMS).read_text().splitlines())
    for name in (*UPDATED.values(), ANDROID):
        if listed.get(name) != hashlib.sha256((folder / name).read_bytes()).hexdigest():
            refuse(f"{name} is not what {SUMS} lists")


def program_in(package: Path, unpacked: Path) -> bytes:
    if package.name == LINUX:
        package.chmod(0o755)
        unpacked.mkdir()
        subprocess.run([str(package), "--appimage-extract"], cwd=unpacked, check=True,
                       stdout=subprocess.DEVNULL)
        return next(unpacked.rglob("x2native")).read_bytes()
    with zipfile.ZipFile(package) as archive:
        name = next(n for n in archive.namelist()
                    if n.endswith(("X-Men Legends II.exe", "Contents/MacOS/x2native")))
        return archive.read(name)


def check_identity(package: Path, version: str, unpacked: Path) -> None:
    """A kept build folder could have left a test's key or version in it."""
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    block = re.search(r"set\(X2_UPDATE_KEYS(.*?)CACHE", cmake, re.DOTALL)
    keys = {key.encode() for key in re.findall(r'"(RW[A-Za-z0-9+/=]{54})"', block[1] if block else "")}
    program = program_in(package, unpacked)
    if len(keys) != 2 or not all(key in program for key in keys):
        refuse(f"{package.name} does not take the release keys")
    if version.encode() + b"\0" not in program:
        refuse(f"{package.name} is not a package of {version}")


def signing(step: str, folder: Path, version: str) -> list[str]:
    tool = Path(shared_dir("self-update", "tools/release_signing.py")) / "tools/release_signing.py"
    return [sys.executable, str(tool), step, str(folder), "--repository", REPOSITORY,
            "--version", version]


def previous_with_updater(version: str) -> str:
    listed = json.loads(output("gh", "release", "list", "--repo", REPOSITORY, "--json",
                               "tagName,isDraft"))
    tag = next(r["tagName"] for r in listed if not r["isDraft"] and r["tagName"] != f"v{version}")
    assets = json.loads(output("gh", "release", "view", tag, "--repo", REPOSITORY, "--json", "assets"))
    names = {asset["name"] for asset in assets["assets"]}
    return tag.removeprefix("v") if LIST[0] in names else ""


def update_the_previous(version: str, folder: Path) -> None:
    previous = previous_with_updater(version)
    if not previous:
        print("release: the version before has no updater, so none is tried")
        return
    download(f"v{previous}", (LINUX, WINDOWS), folder)
    limit = Path(shared_dir("self-update", "tools/github_limit.py")) / "tools/github_limit.py"
    for system, name in (("linux", LINUX), ("windows", WINDOWS)):
        run([sys.executable, str(limit)])
        run([sys.executable, "tools/update_check.py", system, "--live", version,
             "--old", str(folder / name), "--old-version", previous])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("version")
    parser.add_argument("--step", choices=("publish", "update"), required=True)
    options = parser.parse_args()
    version = options.version
    tag = f"v{version}"
    base = ROOT / "build" / "release-finish"
    state = json.loads(output("gh", "release", "view", tag, "--repo", REPOSITORY, "--json", "isDraft"))
    if options.step == "update":
        if state["isDraft"]:
            refuse(f"{tag} is not public yet")
        bootstrap.ensure_shared()
        update_the_previous(version, base / "previous")
        return 0
    if not state["isDraft"]:
        refuse(f"{tag} is public already")
    bootstrap.ensure_shared()
    wait_for_packages(tag)
    # Only the newest release's packages are kept here; GitHub has the others.
    if base.exists():
        shutil.rmtree(base)
    folder = base / "packages"
    download(tag, (*UPDATED.values(), ANDROID, SUMS), folder)
    check_sums(folder)
    for package in UPDATED.values():
        check_identity(folder / package, version, base / "unpacked")
    commit = output("git", "rev-list", "-n1", tag).strip()
    run([*signing("sign", folder, version), "--product", "X-Men Legends II", "--commit", commit,
         "--workflow", f".github/workflows/{WORKFLOW}",
         *(f"{system}={name}" for system, name in UPDATED.items())])
    run(["gh", "release", "upload", tag, "--repo", REPOSITORY,
         *(str(folder / name) for name in LIST)])
    run(signing("compare", folder, version))
    run(["gh", "release", "edit", tag, "--repo", REPOSITORY, "--draft=false"])
    print(f"release: {tag} is public")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
