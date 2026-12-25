#!/usr/bin/env python3
"""Exercise the packaged no-terminal setup path through its SDL dialog boundary."""

from __future__ import annotations

import argparse
from collections.abc import Callable
import json
import os
from pathlib import Path
import select
import shutil
import subprocess
import tempfile
import time


ROOT = Path(__file__).resolve().parents[1]
SCRATCH = ROOT / "scratch/run"
DIALOG_STUB = ROOT / "tests/appimage_dialog_stub.py"


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--appimage", type=Path, required=True,
                        help="the package, or a built x2native")
    parser.add_argument("--game-dir", type=Path, required=True)
    parser.add_argument("--picture", type=Path,
                        help="save the list a system without a file window shows")
    return parser.parse_args()


def stop(process: subprocess.Popen[str]) -> None:
    if process.poll() is not None:
        return
    process.terminate()
    try:
        process.wait(timeout=3)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait(timeout=3)


def start_xvfb(output) -> tuple[subprocess.Popen[str], str]:
    executable = shutil.which("Xvfb")
    if not executable:
        raise SystemExit("appimage setup: Xvfb is required for the dialog probe")
    read_fd, write_fd = os.pipe()
    try:
        process = subprocess.Popen(
            [executable, "-displayfd", str(write_fd), "-screen", "0", "640x480x24",
             "-nolisten", "tcp"],
            pass_fds=(write_fd,),
            text=True,
            stdout=output,
            stderr=subprocess.STDOUT,
        )
    finally:
        os.close(write_fd)
    ready, _, _ = select.select([read_fd], [], [], 5)
    if not ready:
        os.close(read_fd)
        stop(process)
        raise SystemExit("appimage setup: Xvfb did not publish a display")
    with os.fdopen(read_fd, encoding="ascii") as display_output:
        display = display_output.readline().strip()
    if not display:
        stop(process)
        raise SystemExit("appimage setup: Xvfb returned an empty display")
    return process, f":{display}"


def press(environment: dict[str, str], key: str) -> None:
    subprocess.run(["xdotool", "key", key], env=environment, check=True, timeout=30)


def press_browse(environment: dict[str, str]) -> None:
    """Return in the setup window, which is what its Choose button does."""
    subprocess.run(["xdotool", "search", "--sync", "--onlyvisible", "--name",
                    "X-Men Legends II setup", "windowfocus", "--sync"],
                   env=environment, check=True, stdout=subprocess.DEVNULL, timeout=30)
    time.sleep(1)
    press(environment, "Return")


def walk_list(environment: dict[str, str], log: Path, picture: Path | None) -> None:
    """Pick Game and then XMen2.exe in the screen's own list, with the keys alone."""
    def last(said: str) -> str:
        lines = [line for line in log.read_text(encoding="utf-8").splitlines()
                 if "install setup: " + said in line]
        return lines[-1].split("install setup: " + said, 1)[1] if lines else ""

    for folder, name in (("home", "Game"), ("Game", "XMen2.exe")):
        deadline = time.monotonic() + 30
        while not last("in ").split(" (")[0].endswith("/" + folder):
            if time.monotonic() > deadline:
                raise SystemExit(f"appimage setup: the list never showed {folder}")
            time.sleep(0.05)
        for _ in range(200):
            if name.lower() in last("row ").lower():
                break
            press(environment, "Down")
            time.sleep(0.05)
        else:
            raise SystemExit(f"appimage setup: {name} is not in the list")
        if picture and name == "XMen2.exe":
            time.sleep(0.5)
            subprocess.run(["import", "-window", "root", str(picture)],
                           env=environment, check=True, timeout=30)
        press(environment, "Return")


def run_setup(program: list[str], directory: Path, selection: Path, driver: str,
              choose: Callable[[dict[str, str], Path], None] | None = None) -> Path:
    """Start setup with no install chosen, press Browse, `choose`, and return the folder kept."""
    directory.mkdir()
    home = directory / "home"
    home.mkdir()
    (home / "Game").symlink_to(selection.parent)
    stubs = directory / "bin"
    stubs.mkdir()
    (stubs / "zenity").symlink_to(DIALOG_STUB)
    environment = {name: value for name, value in os.environ.items()
                   if name not in ("GAME_PC_DIR", "WAYLAND_DISPLAY")}
    environment |= {
        "DISABLE_LSFG": "1",
        "HOME": str(home),
        "PATH": f"{stubs}{os.pathsep}{environment['PATH']}",
        "SDL_AUDIO_DRIVER": "dummy",
        "SDL_FILE_DIALOG_DRIVER": driver,
        "SDL_JOYSTICK_HIDAPI": "0",
        "SDL_VIDEO_DRIVER": "x11",
        "X2_DIALOG_LOG": str(directory / "dialogs.jsonl"),
        "X2_DIALOG_SELECTION": str(selection),
        "XDG_CONFIG_HOME": str(directory / "config"),
        "XDG_DATA_HOME": str(directory / "data"),
    }
    log = directory / "setup.log"
    with (log.open("w", encoding="utf-8") as output,
          (directory / "xvfb.log").open("w", encoding="utf-8") as xvfb_output):
        xserver, environment["DISPLAY"] = start_xvfb(xvfb_output)
        try:
            process = subprocess.Popen(program, cwd=directory, env=environment, text=True,
                                       stdout=output, stderr=subprocess.STDOUT)
            try:
                press_browse(environment)
                if choose:
                    choose(environment, log)
                kept = directory / "config/xmen2/install-path.txt"
                deadline = time.monotonic() + 30
                while not (kept.is_file() and kept.read_text(encoding="utf-8")):
                    if process.poll() is not None or time.monotonic() > deadline:
                        raise SystemExit("appimage setup: no choice was kept\n"
                                         + log.read_text(encoding="utf-8")[-4000:])
                    time.sleep(0.05)
            finally:
                stop(process)
        finally:
            stop(xserver)
    return Path(kept.read_text(encoding="utf-8").strip())


def main() -> int:
    args = parse_args()
    program = args.appimage.resolve()
    game = args.game_dir.resolve()
    executable = game / "XMen2.exe"
    if not os.access(program, os.X_OK):
        raise SystemExit(f"appimage setup: artifact is not executable: {program}")
    if not executable.is_file():
        raise SystemExit(f"appimage setup: XMen2.exe is missing: {executable}")
    command = [str(program), "--appimage"]

    SCRATCH.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="appimage-setup-probe-", dir=SCRATCH) as raw:
        root = Path(raw)
        chosen = root / "chosen"
        if run_setup(command, chosen, executable, "zenity") != game:
            raise SystemExit("appimage setup: persisted install directory disagrees")
        calls = [json.loads(line) for line in
                 (chosen / "dialogs.jsonl").read_text(encoding="utf-8").splitlines()]
        pickers = [call for call in calls if "--file-selection" in call]
        if len(pickers) != 1:
            raise SystemExit(f"appimage setup: expected one file window, found {len(pickers)}")
        if not any("XMen2.exe or a ZIP" in value for value in pickers[0]):
            raise SystemExit("appimage setup: the file window omitted the game filter")

        kept = run_setup(command, root / "none", executable, "none",
                         lambda environment, log: walk_list(environment, log, args.picture))
        if kept.resolve() != game:
            raise SystemExit("appimage setup: the list's choice was not the one kept")
    print("appimage setup: a choice is kept from the system's file window and from the list")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
