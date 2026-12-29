"""Helpers for live cases on the retail menus: reading GET /menu, reaching a
menu, tapping the game's items, finger buttons and list cards."""

from __future__ import annotations

import json
import time

from live_harness import Case


def keyboard_past_the_intro(case: Case, timeout: float) -> bool:
    """Reach the main menu by key, which is what a phone player cannot do.

    Getting there is not what this case tests; what a finger does once there
    is. The keys stop at the main menu, where Return would start a game.
    """
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        for key in ("Escape", "Return"):
            if read_menu(case).get("menu") == "main":
                time.sleep(1.0)
                return read_menu(case).get("menu") == "main"
            case.http("/key?name=%s&hold=0.3" % key)
            time.sleep(1.5)
    return False


class MenuTimeline:
    """GET /menu sampled until a condition holds, each sample written down."""

    def __init__(self, case: Case, name: str) -> None:
        self.case = case
        self.path = case.dir / name
        self.start = time.monotonic()

    def until(self, done, timeout: float) -> dict:
        deadline = time.monotonic() + timeout
        menu = read_menu(self.case)
        with self.path.open("a") as out:
            while True:
                out.write("%6.2f frames=%d menu=%s popup=%s focus=%s\n" % (
                    time.monotonic() - self.start, self.case.status_frames(),
                    menu.get("menu"), menu.get("popup"),
                    menu.get("focused_row")))
                if done(menu) or time.monotonic() >= deadline:
                    return menu
                time.sleep(0.1)
                menu = read_menu(self.case)


def read_menu(case: Case) -> dict:
    code, body = case.http("/menu")
    if code != 200:
        return {}
    try:
        return json.loads(body)
    except ValueError:
        return {}


def wait_menu(case: Case, name: str, timeout: float) -> dict:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        menu = read_menu(case)
        if menu.get("menu") == name and menu.get("rows") \
                and menu.get("focused_row", -1) >= 0:
            return menu
        time.sleep(0.5)
    return read_menu(case)


def open_options(case: Case) -> dict:
    if not key_to(case, "options"):
        return read_menu(case)
    case.http("/key?name=Return&hold=0.15")
    return wait_menu(case, "options", 20)


def focused_label(menu: dict) -> str:
    rows = menu.get("rows", [])
    at = menu.get("focused_row", -1)
    return rows[at]["label"].lower() if 0 <= at < len(rows) else ""


def key_to(case: Case, label: str) -> bool:
    """Down until the game's own focus is on the row `label`."""
    for _ in range(45):
        if focused_label(read_menu(case)) == label:
            return True
        case.http("/key?name=Down&hold=0.15")
        time.sleep(0.6)
    return focused_label(read_menu(case)) == label


def options_page(case: Case, *path: str) -> bool:
    """From Options' topics into the page `path` leads to, by key."""
    for label in path:
        if not key_to(case, label):
            return False
        case.http("/key?name=Return&hold=0.15")
        time.sleep(0.8)
    return True


def menu_row(menu: dict, label: str) -> dict:
    """The game's row whose label is `label`, lower case."""
    for row in menu.get("rows", []):
        if row["label"].lower() == label:
            return row
    return {}


def finger_tall(button: dict) -> bool:
    """Whether a finger button is at least a finger tall."""
    return bool(button) and button.get("fingers", 0.0) >= 1.0 - 1e-4


def keyboard_into_the_pda(case: Case, timeout: float) -> dict:
    """From a Continue boot, Enter through any conversation and Escape until
    the game's own menu is the PDA."""
    deadline = time.monotonic() + timeout
    menu = read_menu(case)
    while time.monotonic() < deadline and menu.get("menu") != "pda":
        case.http("/key?name=Return&hold=0.2")
        time.sleep(1.0)
        case.http("/key?name=Escape&hold=0.2")
        time.sleep(1.5)
        menu = read_menu(case)
    return menu


def conversation_held(case: Case) -> bool:
    """The game's conversation is shown, as GET /party reads it;
    while it is, the party takes no damage and level-ups wait."""
    code, body = case.http("/party")
    return code != 200 or json.loads(body).get("conversation") is not False


def keyboard_into_gameplay(case: Case, timeout: float) -> dict:
    """From a Continue boot, into the PDA, Escape out of it to gameplay and
    Return through the level's opening conversation, which can start after
    the PDA closes."""
    menu = keyboard_into_the_pda(case, timeout)
    if menu.get("menu") != "pda":
        return menu
    deadline = time.monotonic() + 20
    while time.monotonic() < deadline and menu.get("active") is not False:
        case.http("/key?name=Escape&hold=0.2")
        menu = wait_game_menu(case, lambda m: m.get("active") is False, 3)
    deadline = time.monotonic() + 60
    while time.monotonic() < deadline and conversation_held(case):
        case.http("/key?name=Return&hold=0.2")
        time.sleep(1.0)
    held = conversation_held(case)
    case.check("no conversation holds the party", not held)
    return read_menu(case) if not held else {"active": None}


def wait_game_menu(case: Case, done, timeout: float) -> dict:
    deadline = time.monotonic() + timeout
    menu = read_menu(case)
    while time.monotonic() < deadline and not done(menu):
        time.sleep(0.3)
        menu = read_menu(case)
    return menu
