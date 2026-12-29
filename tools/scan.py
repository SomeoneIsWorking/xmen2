"""Run the product unattended through every menu its console can open, then
print the owners' run-end reports.

    uv run --frozen python tools/scan.py [--port N] [--binary PATH]

Each state is reached by a title-owned route: `boot.mode=menu` for the title
menu, `X2_BOOT_MAP` for a level, and the console's `openmenu <name>` for each
menu. The only input is a tap answering the level's opening line, which
otherwise stays up under every menu. Touch play is forced on so the touch
owners run.
"""

from __future__ import annotations

import argparse
import sys
import time
import urllib.parse
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from live_game import live_controls
from live_harness import BINARY, DEFAULT_PORT, Case, RunOptions
from live_menu import read_menu

# The online lobby's screens, in the order retail's front end opens them
# (src/native/lan_session_director.cpp); join last, since with no session
# its popup stays up over whatever opens after it.
LOBBY_MENUS = ("online", "campaign_lobby", "game_options", "host", "player_game_options", "games_list",
               "players_list", "join")
# The front end ends on the join room's popup.
FRONT_END_MENUS = ("options", "options_controller", *LOBBY_MENUS)
LEVEL_MENUS = ("pda", "options", "options_controller", "team", "shop", "stash", "codex", "worldmap", "review",
               "region", "danger_room", "automap", "trivia", "image_viewer", "credits", "personal")
REPORT_PREFIX = "menu touch gap:"
IDLE_SECONDS = 3.0


LEVEL = "act2/jungle/jungle1"


def tap(case: Case, at: dict, hold: float = 0.3) -> bool:
    down = case.http("/touch?x=%g&y=%g&phase=down" % (at["x"], at["y"]))
    time.sleep(hold)
    up = case.http("/touch?x=%g&y=%g&phase=up" % (at["x"], at["y"]))
    return down[0] == 200 and up[0] == 200


def past_opening_line(case: Case, timeout: float) -> bool:
    """The level's opening line answered by a tap on its card, gameplay's
    controls drawn."""
    deadline = time.monotonic() + timeout
    calm = 0
    while time.monotonic() < deadline:
        menu = read_menu(case)
        shown = menu.get("conversation")
        if shown and shown.get("accepts") and shown.get("responses"):
            tap(case, shown["responses"][0]["tap"])
            calm = 0
        elif not shown and live_controls(case):
            calm += 1
            if calm >= 4:
                return True
        time.sleep(0.5)
    return False


def wait_menu_named(case: Case, name: str, timeout: float) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if read_menu(case).get("menu") == name:
            return True
        time.sleep(0.5)
    return False


def open_menu(case: Case, name: str) -> str:
    """Open `name` by its route; the menu name it should show."""
    case.http("/console?command=" + urllib.parse.quote("openmenu " + name))
    return name


def open_menus(case: Case, names: tuple[str, ...]) -> list[str]:
    missed = []
    for name in names:
        shown = open_menu(case, name)
        if not wait_menu_named(case, shown, 15):
            missed.append(name)
            continue
        time.sleep(IDLE_SECONDS)
    return missed


def run_state(name: str, port: int, env: dict[str, str], settle: str,
              menus: tuple[str, ...],
              options: RunOptions) -> tuple[list[str], list[str]]:
    case = Case("scan-" + name, port, options)
    case.prepare_profile(["boot.mode=menu", "input.touch_controls=2"])
    case.launch(env)
    missed: list[str] = []
    try:
        case.wait_control(120)
        settled = (wait_menu_named(case, settle, 300) if settle
                   else past_opening_line(case, 300))
        if not settled:
            missed.append(settle)
        else:
            time.sleep(IDLE_SECONDS)
            missed += open_menus(case, menus)
    finally:
        case.shutdown()
    lines = [line.split(REPORT_PREFIX, 1)[1].strip()
             for line in case.log_text().splitlines() if REPORT_PREFIX in line]
    return lines, missed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    parser.add_argument("--binary", type=Path, default=BINARY)
    args = parser.parse_args()
    options = RunOptions(binary=args.binary)
    states = (
        ("front-end", {}, "main", FRONT_END_MENUS),
        ("level", {"X2_BOOT_MAP": LEVEL}, "", LEVEL_MENUS),
    )
    for name, env, settle, menus in states:
        lines, missed = run_state(name, args.port, env, settle, menus,
                                        options)
        print("== %s" % name)
        for line in lines:
            print("  " + line)
        for menu in missed:
            print("  not reached: %s" % (menu or "gameplay"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
