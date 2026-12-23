"""One filmed run of the game and what a take is made of: controllers, fingers, levels and enemies.

The game runs hidden and silent under re-harness film_slow, which slows its clock and stands in for its
controllers. The profile is the take's own, with the music at 0.
"""

from __future__ import annotations

import contextlib
import json
import math
import os
import shutil
import subprocess
import sys
import threading
import time
import urllib.parse
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SHARED = Path(os.environ.get("SHARED_DIR") or ROOT.parents[1] / "shared") / "re-harness" / "tools"
sys.path[:0] = [str(SHARED), str(ROOT / "tools")]
import live_menu  # noqa: E402
from film_slow import PLAYSTATION, XBOX, Film  # noqa: E402
from live_harness import Case  # noqa: E402

SAVE = ROOT / "env-assets/saves/Activision/X-Men Legends 2/Save/autosave0.save"
SAVE_DIR = "Activision/X-Men Legends 2/Save"
GPU_LIMIT_MB = 2500
"""A run that holds more graphics memory than this is stopped: it would starve the whole machine."""


def gpu_mb(pid: int) -> int:
    """Graphics memory a process holds, from the kernel's count for each of its device files."""
    clients: dict[str, int] = {}
    for path in Path(f"/proc/{pid}/fdinfo").glob("*"):
        with contextlib.suppress(OSError):
            facts = dict(line.split(":", 1) for line in path.read_text().splitlines() if ":" in line)
            client = facts.get("drm-client-id", "").strip()
            if client:
                sizes = [facts.get(f"drm-total-{kind}", "0 KiB").split() for kind in ("gtt", "vram")]
                clients[client] = sum(int(size) // (1024 if unit[0] == "KiB" else 1) for size, *unit in sizes)
    return sum(clients.values())


class Stage:
    def __init__(self, out: Path, name: str, port: int, size: tuple[int, int], pads: str = "x",
                 settings: tuple[str, ...] = (), presence: bool = False, boot: str = "continue") -> None:
        self.out, self.name, self.size, self.rate = out / name, name, size, 1.0
        shutil.rmtree(self.out, ignore_errors=True)
        save = self.out / "profile" / SAVE_DIR
        save.mkdir(parents=True)
        shutil.copy(out / "seed/settings.dat", save)
        shutil.copy(SAVE, save)
        lines = ("video.mode=windowed", f"video.width={size[0]}", f"video.height={size[1]}",
                 f"boot.mode={boot}", *settings)
        (self.out / "profile/x2native.conf").write_text("\n".join(lines) + "\n")
        self.film = Film(self.out, size, 22050, tuple({"x": XBOX, "p": PLAYSTATION}[pad] for pad in pads))
        environment = {key: value for key, value in os.environ.items() if not key.startswith("X2_")}
        environment |= self.film.environment() | {
            "X2_SHOT": self.film.FRAME, "X2_SHOT_EVERY": "1", "SDL_AUDIODRIVER": "dummy",
            "X2_SAVE_DIR": str(self.out / "profile"), "X2_LOG_DIR": str(self.out / "logs")}
        command = [str(ROOT / "build/native/x2native"), os.environ["X2_TRAILER_GAME"], "--no-window",
                   f"--control={port}", "--set", f"live.directory={self.out}",
                   "--set", f"lan.presence={int(presence)}"]
        self.case = Case(name, port)
        self.case.dir = self.case.shot_dir = self.out
        with (self.out / "run.log").open("wb") as log:
            self.game = subprocess.Popen(command, cwd=ROOT, env=environment, stdout=log, stderr=subprocess.STDOUT)
        self.case.proc = self.game
        threading.Thread(target=self._guard, daemon=True).start()
        self.case.wait_control(120)

    def __enter__(self) -> Stage:
        return self

    def __exit__(self, *_: object) -> None:
        self.film.rate(1)
        self.game.terminate()
        try:
            self.game.wait(20)
        except subprocess.TimeoutExpired:
            self.game.kill()

    def _guard(self) -> None:
        while self.game.poll() is None:
            if gpu_mb(self.game.pid) > GPU_LIMIT_MB:
                print(f"trailer: {self.name} holds too much graphics memory: stopped", flush=True)
                self.game.kill()
            time.sleep(3)

    # The control channel

    def get(self, path: str) -> str:
        return self.case.http(path)[1].decode(errors="replace")

    def script(self, code: str) -> None:
        self.get("/script?text=" + urllib.parse.quote(code))

    def party(self) -> dict:
        with contextlib.suppress(ValueError):
            return json.loads(self.get("/party"))
        return {}

    def in_level(self, seconds: float = 200) -> None:
        """Until the heroes are there and nobody talks."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            party = self.party()
            if party.get("heroes") and party.get("conversation") is False:
                return
            if party.get("conversation"):
                self.get("/key?name=Return&hold=0.2")
            time.sleep(1)
        raise SystemExit(f"trailer: {self.name}: no level came up; see {self.out / 'run.log'}")

    def go(self, level: str, safe: bool = True) -> None:
        """To a level. Not `safe` online: a script run on one side alone ends the session."""
        self.in_level()
        time.sleep(2)
        self.get("/console?command=" + urllib.parse.quote("loadmap " + level))
        time.sleep(6)
        self.in_level()
        time.sleep(4)
        for hero in range(1, 5) if safe else ():
            self.script(f"setInvulnerable('_HERO{hero}_','TRUE')")

    def foes(self, kind: str, places: list[tuple[int, int]]) -> None:
        for number, (x, y) in enumerate(places):
            self.script(f"spawn('_ACTIVE_HERO_','{kind}','f{number}',' {x} {y} 0 ',' 0 0 0 ')")

    # Controllers

    def press(self, button: str, pad: int = 0) -> None:
        self.film.press(pad, button)

    def power(self, button: str, pad: int = 0) -> None:
        one = self.film.pads[pad]
        one.axis("rt", 1)
        self.film.sleep(0.12)
        self.film.press(pad, button, 0.15)
        self.film.sleep(0.08)
        one.axis("rt", 0)

    def stick(self, x: float, y: float, pad: int = 0) -> None:
        self.film.pads[pad].axis("lx", x)
        self.film.pads[pad].axis("ly", y)

    def down(self) -> None:
        self.film.pads[0].axis("dy", 1)
        self.film.sleep(0.12)
        self.film.pads[0].axis("dy", 0)

    def play(self, moves: str, pad: int = 0) -> None:
        """`moves` by one player: a button, a power as Pa, or a wait in film seconds."""
        for move in moves.split():
            if move[0] == "P":
                self.power(move[1:], pad)
            elif move[0].isdigit():
                self.film.sleep(float(move))
            else:
                self.press(move, pad)

    def together(self, *players: str) -> None:
        threads = [threading.Thread(target=self.play, args=(moves, pad)) for pad, moves in enumerate(players)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()

    def join_all(self) -> None:
        for pad in range(1, len(self.film.pads)):
            self.get(f"/assignment?player={pad + 1}&pad={pad}")
        for pad in range(1, len(self.film.pads)):
            self.film.press(pad, "start", 0.15)
            time.sleep(0.8)

    def pick(self, label: str) -> None:
        """Down to the row `label`, and press it."""
        for _ in range(30):
            if live_menu.focused_label(live_menu.read_menu(self.case)) == label:
                self.press("a")
                time.sleep(3)
                return
            self.down()
            time.sleep(0.5)
        raise SystemExit(f"trailer: {self.name}: no row {label!r}")

    def seek(self, hero: str, enemy: str, seconds: float, moves: str = "", near: float = 170) -> None:
        """Walks `hero` up to the nearest `enemy` for `seconds`, using `moves` in turn once there.

        The directions are deadzone3's: which way is right and up on its screen.
        """
        right, up = (-0.905, -0.424), (0.424, -0.905)
        queue, end = moves.split(), time.monotonic() + seconds
        while time.monotonic() < end:
            mine = next((x for x in self.party().get("heroes", []) if x["definition"] == "hero_" + hero), None)
            foes = json.loads(self.get("/entities?match=" + enemy))["entities"]
            if not mine or not foes:
                self.stick(0, 0)
                time.sleep(0.2)
                continue
            dx, dy = min(((foe["x"] - mine["x"], foe["y"] - mine["y"]) for foe in foes), key=lambda way: math.hypot(*way))
            far = math.hypot(dx, dy) or 1
            self.stick((dx * right[0] + dy * right[1]) / far, -(dx * up[0] + dy * up[1]) / far)
            if far < near and queue:
                queue.append(queue.pop(0))
                self.play(queue[-1])
                self.film.sleep(0.25)
            else:
                self.film.sleep(0.1)
        self.stick(0, 0)

    # Filming

    def start(self, slower: float) -> None:
        self.film.rate(slower)
        self.rate = slower
        time.sleep(0.6)
        self.film.start("take")
        self.began = time.monotonic()
        self.fingers: list[list[float]] = []

    def stop(self) -> None:
        self.film.stop()
        self.film.rate(1)
        shutil.move(self.out / "take.mov", self.out.parent / f"{self.name}.mov")
        print(f"trailer: {self.name} filmed", flush=True)

    def now(self) -> float:
        return (time.monotonic() - self.began) / self.rate

    def finger(self, x: float, y: float, seconds: float, to: tuple[float, float] | None = None) -> None:
        """A finger down at x, y for `seconds`, sliding to `to`; noted in `fingers`, to be drawn by cut.py."""
        def touch(phase: str, part: float) -> None:
            at = [(start + (end - start) * part) / side for start, end, side in zip((x, y), to or (x, y), self.size, strict=True)]
            self.get(f"/touch?x={at[0]:.4f}&y={at[1]:.4f}&phase={phase}")

        first = self.now()
        touch("down", 0)
        for step in range(1, 5) if to else ():
            self.film.sleep(seconds / 8)
            touch("motion", step / 4)
        self.film.sleep(seconds / 2 if to else seconds)
        touch("up", 1)
        self.fingers.append([round(first, 3), round(self.now(), 3), x, y, *(to or (x, y))])
