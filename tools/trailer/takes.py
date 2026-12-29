#!/usr/bin/env python3
"""Films the trailer's takes with the program in build/native (docs/plans/0244).

    X2_TRAILER_GAME=<the installed game> tools/trailer/takes.py OUT [TAKE ...]

OUT/seed/settings.dat is a profile's settings with the music at 0 and the effects full. Each take becomes
OUT/<take>.mov and waits for its own turn in build_turn.py's queue. cut.py makes the trailers from them.
"""

from __future__ import annotations

import json
import os
import subprocess
import sys
import time
from pathlib import Path

from stage import SHARED, Stage, live_menu

RANGER, MERCENARY = "_ms_ss_mikhailranger_a", "_ms_ss_mercenary_a"
NETWORK = "ip link set lo up; ip link add lan0 type dummy; ip addr add 10.88.0.1/24 brd + dev lan0; ip link set lan0 up; "
FIGHT = "0.3 Pa 0.35 a 0.35 a 0.4 Pb 0.5 Px 0.3 a 0.4 a 0.4 Pa 0.4 Pb 0.3 a 0.4 Px 0.4 a 0.5 Pa 0.5 Pb 0.6 a"


def grid(x: int, y: int, columns: int, rows: int, step: tuple[int, int]) -> list[tuple[int, int]]:
    return [(x + step[0] * column, y + step[1] * row) for row in range(rows) for column in range(columns)]


def wide(out: Path, name: str) -> None:
    """The same fight at each width."""
    width = int(name.split("-")[1])
    with Stage(out, name, 18831, (width, 1080)) as stage:
        stage.go("act2/jungle/jungle5")
        stage.stick(0, -1)
        time.sleep(0.9)
        stage.stick(0, 0)
        time.sleep(1.5)
        stage.foes(MERCENARY, grid(150, -60, 2, 4, (30, 35)))
        stage.start(5)
        stage.play(FIGHT)
        stage.stop()


def shadow(out: Path, name: str) -> None:
    """The same moment without and with the shadows."""
    with Stage(out, name, 18832, (1920, 1080), settings=(f"video.dynamic_shadows={int(name == 'shadow-on')}",)) as stage:
        stage.go("act4/newyork/newyork5")
        time.sleep(4)
        stage.press("b")
        time.sleep(3)
        stage.start(5)
        stage.play("1.2 Pa 1.3 Pb 1.6")
        stage.stop()


def four(out: Path, name: str) -> None:
    with Stage(out, name, 18833, (1920, 1080), pads="xpxx") as stage:
        stage.go("act1/deadzone/deadzone2")
        stage.join_all()
        time.sleep(1)
        stage.foes(RANGER, grid(90, -40, 3, 3, (25, 40)))
        time.sleep(1)
        stage.start(5)
        stage.together("0.3 Pa 0.4 Pb 0.3 a 0.3 a 0.4 Px 0.3 a 0.3 a 0.5 Pa 0.3 a 0.4 Pb 0.3 a",
                       "0.1 0.4 Pa 0.4 Pa 0.4 Px 0.4 Pa 0.4 Pb 0.4 Pa 0.4 Px",
                       "0.2 0.4 Px 0.3 a 0.4 Pa 0.4 Pb 0.3 a 0.4 Pa 0.4 Px",
                       "0.3 0.4 Pb 0.4 Pa 0.4 Px 0.3 a 0.4 Pa 0.4 Pb 0.4 Pa")
        stage.stop()


def touch(out: Path, name: str) -> None:
    """Fingers on the overlay's stick and buttons, as /controls places them at this size."""
    pawn, beam, burst, fist, smash, stick = (1465, 760), (1415, 945), (1785, 731), (1785, 945), (1571, 945), (270, 810)
    with Stage(out, name, 18834, (1920, 1080), pads="") as stage:
        stage.go("act1/deadzone/deadzone2")
        stage.get("/touch?x=0.5&y=0.4")
        time.sleep(3)
        stage.foes(RANGER, grid(190, -60, 2, 4, (30, 35)))
        stage.start(4)
        for wait, place, seconds, to in (
                (0.25, stick, 1.1, (290, 660)), (0.1, pawn, 0.16, None), (0.65, burst, 0.16, None),
                (0.6, stick, 0.55, (390, 730)), (0.05, fist, 0.12, None), (0.18, fist, 0.12, None),
                (0.18, beam, 0.16, None), (0.75, smash, 0.14, None), (0.4, burst, 0.16, None)):
            stage.film.sleep(wait)
            stage.finger(*place, seconds, to)
        stage.film.sleep(0.8)
        (out / "touch.json").write_text(json.dumps(stage.fingers))
        stage.stop()


def menus(out: Path, name: str) -> None:
    """The code page, in a network of its own, or the Buttons page."""
    with Stage(out, name, 18835, (1920, 1080), boot="menu", presence=name == "code") as stage:
        live_menu.wait_menu(stage.case, "main", 250)
        time.sleep(3)
        if name == "code":
            for _ in range(2):  # the first visit makes the code, which takes a while
                stage.pick("play online")
                stage.pick("ready")
                stage.pick("friend code")
                time.sleep(12)
                stage.press("b")
                time.sleep(3)
                stage.press("b")
                time.sleep(3)
            stage.pick("play online")
            stage.pick("ready")
            stage.start(3)
            stage.film.sleep(0.4)
            stage.down()
            stage.film.sleep(0.4)
            stage.down()
            stage.play("0.6 a 2.5")
        else:
            for row in ("options", "controls", "player 1"):
                stage.pick(row)
            while live_menu.focused_label(live_menu.read_menu(stage.case)) != "buttons":
                stage.down()
                time.sleep(0.5)
            stage.start(3)
            stage.play("0.4 a 0.9")
            for _ in range(3):
                stage.down()
                stage.film.sleep(0.45)
            stage.play("a 1.0 rb 1.2")
            stage.down()
            stage.film.sleep(1.5)
        stage.stop()


def wait_for(path: Path) -> None:
    end = time.monotonic() + 600
    while not path.exists():
        if time.monotonic() > end:
            raise SystemExit(f"trailer: {path.name} never came")
        time.sleep(0.2)


def online(out: Path, name: str) -> None:
    """Both screens of one online game, each copy in a network of its own, joined by one cable."""
    host = name == "online-host"
    for mark in ("host-up", "friend-in") if host else ():
        (out / mark).unlink(missing_ok=True)
    friend = subprocess.Popen(["unshare", "-nu", "--fork", "sh", "-c", FRIEND_NETWORK, sys.executable, __file__, str(out),
                               "online-friend"]) if host else None
    if friend:
        wire(friend.pid)
    with Stage(out, name, 18836 if host else 18837, (1280, 960), boot="continue" if host else "menu", presence=True) as stage:
        if host:
            stage.go("act1/deadzone/deadzone3", safe=False)
            (out / "host-up").touch()
        else:
            live_menu.wait_menu(stage.case, "main", 250)
            wait_for(out / "host-up")
            time.sleep(8)
            stage.pick("join player1")
            while len(stage.party().get("heroes", [])) < 4:
                time.sleep(2)
            time.sleep(6)
            (out / "friend-in").touch()
        wait_for(out / "friend-in")
        hero, moves = ("magneto", "Px a Pb a Pa a") if host else ("cyclops", "Pa a Px a Pb")
        # Enemies are the level's own: one spawned on one side ends the session.
        stage.seek(hero, "mikhail", 2.6)
        stage.start(4)
        stage.seek(hero, "mikhail", 36, moves)
        stage.stop()
        if friend:
            friend.wait(120)


FRIEND_NETWORK = ("hostname player2; ip link set lo up; while ! ip link show veth1 >/dev/null 2>&1; do sleep .1; done; "
                  "ip addr add 10.77.0.2/24 brd + dev veth1; ip link set veth1 up; ip route add default via 10.77.0.1; "
                  'exec "$0" "$@"')


def wire(friend: int) -> None:
    """A cable from this network to the friend's, which is the friend's first child's."""
    children = Path(f"/proc/{friend}/task/{friend}/children")
    while not children.read_text().split():
        time.sleep(0.1)
    child = children.read_text().split()[0]
    for command in ("hostname player1", "ip link set lo up", "ip link add veth0 type veth peer name veth1",
                    f"ip link set veth1 netns {child}", "ip addr add 10.77.0.1/24 brd + dev veth0",
                    "ip link set veth0 up", "ip route add default via 10.77.0.2"):
        subprocess.run(command.split(), check=True)


TAKES = {"wide-1440": wide, "wide-1920": wide, "wide-2560": wide, "shadow-off": shadow, "shadow-on": shadow,
         "four": four, "touch": touch, "code": menus, "controls": menus, "online-host": online, "online-friend": online}


def main() -> int:
    out, names = Path(sys.argv[1]).resolve(), sys.argv[2:]
    if len(names) == 1 and os.environ.get("X2_TRAILER_TURN"):
        TAKES[names[0]](out, names[0])
        return 0
    for name in names or [take for take in TAKES if take != "online-friend"]:
        alone = {"code": ["unshare", "-Urnu", "--fork", "sh", "-c", NETWORK + 'exec "$0" "$@"'],
                 "online-host": ["unshare", "-Urnu", "--fork"]}.get(name, [])
        jobs, memory = ("4", "2400") if name == "online-host" else ("3", "1500")
        subprocess.run([sys.executable, str(SHARED / "build_turn.py"), "--jobs", jobs, "--memory", memory, "xmen2",
                        "timeout", "15m", *alone, sys.executable, __file__, str(out), name],
                       env={**os.environ, "X2_TRAILER_TURN": "1"}, check=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
