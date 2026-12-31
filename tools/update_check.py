#!/usr/bin/env python3
"""Update a finished package to another one, the way a player does from Options.

    tools/update_check.py linux                 # and windows, under Wine
    tools/update_check.py linux --live 0.5.13 --old PACKAGE --old-version 0.5.12

It builds two versions that take a test key of its own, installs the older one
in a folder with a space and an accent, chooses its Updates row, and waits for
the newer one to run in its place with the player's settings and saves kept. The
release comes from this computer (shared/self-update, tools/local_release.py).
The runs are hidden and silent; pictures stay in scratch/run/update-check.

With --live the older package is one from the release page and the newer one is
the release that is public now, with its real signature.
"""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import time
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / "tools"))

import bootstrap  # noqa: E402
import run as launcher  # noqa: E402
from live_harness import Case, RunOptions  # noqa: E402
from live_menu import key_to, open_options, options_page, read_menu, wait_menu  # noqa: E402
from shared_dir import shared_dir  # noqa: E402

FOLDER = ROOT / "scratch" / "run" / "update-check"
REPOSITORY = "SomeoneIsWorking/xmen2"
PRODUCT = "X-Men Legends II"
OLD, NEW = "1.0.0", "1.1.0"
NOTES = """## New

- **The game updates itself**: Options, Updates.
- The version before is kept until the new one has started.
"""
PACKAGES = {
    "linux": ("linux-x86_64", "X-Men-Legends-II-x86_64.AppImage"),
    "windows": ("windows-x86_64", "X-Men-Legends-II-windows-x86_64.zip"),
}
WINDOWS_BUILD = ROOT / "build" / "windows-x86_64"
UPDATE_SECONDS = 420.0
ROW = "new version"


def refuse(message: str) -> None:
    raise SystemExit(f"update_check: {message}")


def run(command: list[str]) -> None:
    print("+", " ".join(command), flush=True)
    if subprocess.run(command, cwd=ROOT, check=False).returncode:
        refuse(f"failed: {' '.join(command)}")


def build(system: str, version: str, key: str) -> Path:
    # Inside build/, which the AppImage container mounts.
    package = ROOT / "build" / "update-check" / version / PACKAGES[system][1]
    package.parent.mkdir(parents=True, exist_ok=True)
    package.unlink(missing_ok=True)
    identity = ["--release-version", version, "--test-update-key", key]
    python = [sys.executable]
    if system == "linux":
        run([*python, "tools/appimage_container.py", *identity, "--output", str(package)])
    else:
        run([*python, "tools/build_windows.py", "--build-dir", str(WINDOWS_BUILD), "--build-type",
             "Release", "--jobs", "3", "--target", "x2native", *identity])
        run([*python, "tools/package_windows.py", "--build-dir", str(WINDOWS_BUILD),
             "--output", str(package)])
    return package


def install(system: str, package: Path, folder: Path) -> Path:
    """The program a player would start."""
    folder.mkdir(parents=True)
    if system == "linux":
        program = folder / "X-Men game.AppImage"
        shutil.copyfile(package, program)
        program.chmod(0o750)
        return program
    with zipfile.ZipFile(package) as archive:
        archive.extractall(folder)
    return next(folder.rglob(f"{PRODUCT}.exe"))


def free_port() -> int:
    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        return int(probe.getsockname()[1])


class Installed(Case):
    """An installed package with a home of its own. Its process changes as it
    updates, so only the version it says tells the two apart."""

    def __init__(self, system: str, program: Path, api: str) -> None:
        super().__init__("update", free_port(), RunOptions(
            binary=program, pacing="uncapped", runner=("wine",) if system == "windows" else ()))
        self.system = system
        self.dir = FOLDER / system / "run"
        self.profile = self.dir / "profile"
        self.log_path = self.dir / "run.log"
        self.shot_dir = self.dir / "shots"
        self.home = FOLDER / system / "home"
        self.home.mkdir(parents=True)
        self.prefix = FOLDER / system / "wine"
        self.screen: subprocess.Popen | None = None
        self.prepare_profile(["boot.mode=menu", "update.check=1"])
        self.runtime_settings = [f"live.directory={self.dir}"]
        if api:
            self.runtime_settings.append(f"update.api={api}")

    def environment(self) -> dict[str, str]:
        values = {"HOME": str(self.home), "XDG_CONFIG_HOME": str(self.home / "config"),
                  "XDG_DATA_HOME": str(self.home / "data"), "WINEPREFIX": str(self.prefix)}
        if self.system == "windows":
            values |= {"LANG": "en_US.UTF-8", "WINEDEBUG": "-all",
                       "WINEDLLOVERRIDES": "winemenubuilder.exe=d;mscoree=d;mshtml=d"}
        return values

    def begin(self) -> None:
        if self.system == "windows":
            self.open_screen()
            run(["env", *(f"{k}={v}" for k, v in self.environment().items()),
                 "wine", "wineboot", "--init"])
        self.launch(self.environment())

    def open_screen(self) -> None:
        """Wine makes no window without a screen, even a hidden one: a Gamescope of its own,
        which nobody sees, for as long as the check runs."""
        os.environ.pop("WAYLAND_DISPLAY", None)
        self.screen = subprocess.Popen(
            ["gamescope", "--backend", "headless", "-W", "1280", "-H", "720", "--",
             "sh", "-c", "echo $DISPLAY; exec sleep infinity"],
            stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        assert self.screen.stdout is not None
        for line in self.screen.stdout:
            if line.startswith(":"):
                os.environ["DISPLAY"] = line.strip()
                return
        refuse("Gamescope opened no screen for Wine")

    def end(self) -> None:
        self.shutdown()
        if self.screen is not None:
            self.screen.terminate()
            self.screen.wait(timeout=20)
        if self.system == "windows":
            for step in ("-k", "-w"):
                subprocess.run(["wineserver", step], env=os.environ | self.environment(), check=False)
            # Not followed: the installation links drive Z: to /.
            shutil.rmtree(self.prefix)

    def version(self) -> str | None:
        code, body = self.http("/status", timeout=3.0)
        return json.loads(body).get("version", "") if code == 200 else None

    def wait_version(self, version: str, seconds: float) -> None:
        self.wait_for(f"version {version} runs", lambda: self.version() == version, seconds)

    def wait_for(self, what: str, ready, seconds: float) -> None:
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            if ready():
                self.check(what, True)
                return
            if self.system == "linux" and not self.alive():  # one process all through
                refuse(f"the game is gone before: {what}; log: {self.log_path}")
            time.sleep(0.25)
        self.shot("stuck")
        refuse(f"not within {seconds:.0f} s: {what}; row {self.row()!r}; log: {self.log_path}")

    def row(self) -> str:
        return next((str(r.get("value")) for r in read_menu(self).get("rows", [])
                     if r["label"].lower() == ROW), "")

    def updates_page(self) -> None:
        wait_menu(self, "main", 240)
        time.sleep(2.0)
        self.shot(f"main-{self.version()}")
        open_options(self)
        if not options_page(self, "updates"):
            refuse(f"the Updates page did not open; log: {self.log_path}")
        if not key_to(self, ROW):
            refuse(f"the Updates page has no {ROW!r} row")
        self.shot(f"updates-{self.version()}")


def previous_kept(program: Path) -> bool:
    return any(program.parent.glob(".*/previous")) or any(program.parent.glob(".*/record.json"))


SAVES = Path("Activision", "X-Men Legends 2", "Save")


def saves_of(game: Installed) -> dict[str, bytes]:
    return {file.name: file.read_bytes() for file in (game.profile / SAVES).glob("*.save")}


def update(system: str, program: Path, old: str, new: str, api: str) -> None:
    game = Installed(system, program, api)
    settings = game.profile / "x2native.conf"
    (game.profile / SAVES).mkdir(parents=True, exist_ok=True)
    for name in ("saveslot0.save", "saveslot4.save", "autosave0.save"):
        (game.profile / SAVES / name).write_bytes(f"the player's {name}".encode())
    saves = saves_of(game)
    try:
        game.begin()
        game.wait_version(old, 240)
        game.updates_page()
        before = settings.read_bytes()
        game.wait_for(f"the page offers {new}", lambda: game.row() == f"Install {new}", 60)
        game.http("/key?name=Return&hold=0.15")
        game.wait_version(new, UPDATE_SECONDS)
        game.wait_for("the version before is removed", lambda: not previous_kept(program), 240)
        game.check("the player's settings are kept", settings.read_bytes() == before)
        game.check("the player's saves are kept", saves_of(game) == saves)
        game.updates_page()
        game.http("/key?name=Return&hold=0.15")
        game.wait_for("the new version is the newest", lambda: game.row() == "Up to Date", 60)
        game.shot("updated")
    finally:
        game.end()
    if game.finish():
        refuse("a check failed")


def same_files(system: str, package: Path, program: Path) -> bool:
    if system == "linux":
        return (program.read_bytes() == package.read_bytes()
                and program.stat().st_mode & 0o777 == 0o750)
    with zipfile.ZipFile(package) as archive:
        inside = next(n for n in archive.namelist() if n.endswith(f"{PRODUCT}.exe"))
        top = program.parents[len(Path(inside).parts) - 1]
        return all((top / name).read_bytes() == archive.read(name)
                   for name in archive.namelist() if not name.endswith("/"))


def check(system: str) -> None:
    tool = [sys.executable, shared_dir("self-update", "tools/local_release.py")
            + "/tools/local_release.py"]
    keys = str(FOLDER / system / "keys")
    key = subprocess.run([*tool, "key", keys, "working"], check=True, capture_output=True,
                         text=True).stdout.strip()
    old, new = build(system, OLD, key), build(system, NEW, key)
    program = install(system, old, FOLDER / system / "Oyun é")
    notes = FOLDER / system / "notes.md"
    notes.write_text(NOTES, encoding="utf-8")
    server = subprocess.Popen(
        [*tool, "serve", keys, "--key", "working", "--repository", REPOSITORY, "--product", PRODUCT,
         "--version", NEW, "--notes", str(notes), f"{PACKAGES[system][0]}={new}"],
        stdout=subprocess.PIPE, text=True)
    try:
        assert server.stdout is not None
        update(system, program, OLD, NEW, server.stdout.readline().strip())
    finally:
        server.kill()
        server.wait(timeout=10)
    if not same_files(system, new, program):
        refuse(f"{program} is not the newer package's")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("system", choices=tuple(PACKAGES))
    parser.add_argument("--live", default="", metavar="VERSION")
    parser.add_argument("--old", type=Path, metavar="PACKAGE")
    parser.add_argument("--old-version", default="")
    options = parser.parse_args()
    launcher.load_dotenv()
    if not Path(os.environ.get("GAME_PC_DIR", "")).is_dir():
        refuse("GAME_PC_DIR is not a directory; set it in .env")
    os.environ["GAME_PC_DIR"] = str(Path(os.environ["GAME_PC_DIR"]).resolve())
    bootstrap.ensure_shared()
    if (FOLDER / options.system).exists():
        shutil.rmtree(FOLDER / options.system)
    if options.live:
        if options.old is None or not options.old_version:
            parser.error("--live needs --old and --old-version")
        program = install(options.system, options.old, FOLDER / options.system / "Oyun é")
        update(options.system, program, options.old_version, options.live, "")
    else:
        check(options.system)
    print(f"update_check: the {options.system} package replaced itself with the newer one")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
