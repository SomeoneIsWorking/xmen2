"""Live case for the team menu with a controller (issue #279).

`team-pad` continues the seeded save, has the game open its team menu and
presses A once on the party: the selected hero's details open. A shot of both
screens shows the button bar.
"""

from __future__ import annotations

import time

from live_cases_options_pages import pad
from live_cases_touch_team import console
from live_harness import Case
from live_menu import wait_game_menu


def assign_pad(case: Case, timeout: float) -> bool:
    """Gives player 1 the virtual controller once it is plugged in."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        code, _ = case.http("/assignment?player=1&pad=0")
        if code == 200:
            return True
        time.sleep(0.5)
    return False


def open_party(case: Case, timeout: float) -> dict:
    """Asks for the team menu until play has begun and it is up."""
    deadline = time.monotonic() + timeout
    menu: dict = {}
    while time.monotonic() < deadline and menu.get("mode") != 0:
        console(case, "openmenu team")
        menu = wait_game_menu(case, lambda m: m.get("mode") == 0, 3)
    return menu


def case_team_pad(case: Case) -> None:
    case.prepare_profile(["boot.mode=continue", "video.mode=windowed",
                          "video.width=1600", "video.height=900"])
    case.seed_save("autosave0.save")
    case.launch({"X2_VIRTUAL_PAD": "f600"})
    case.wait_control(60)
    case.check("player 1 has the controller", assign_pad(case, 120))
    case.check("the team menu opened on its party",
               open_party(case, 120).get("mode") == 0)
    case.shot("party")
    pad(case, "a")
    details = wait_game_menu(case, lambda m: m.get("mode") == 2, 5)
    case.shot("details")
    case.check("A opens the selected hero's details", details.get("mode") == 2,
               "mode %s" % details.get("mode"))
