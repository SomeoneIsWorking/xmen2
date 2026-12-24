"""Live case for a player's own pages in Options (plan #218).

`options-pages` opens the game's Options from the main menu in a 1600x900
window with a virtual controller and walks Controls:

- Controls lists the four players; a click on Player 2 opens its page, and
  Right on Keyboard gives it one and saves it; Escape goes back up to
  Player 2's row, not the main menu;
- on Player 1's Keys, Return on Move Forward waits for a key, T becomes its
  binding and is saved, and neither T nor the Return that started it reaches
  the menu; Escape while waiting cancels and leaves the page up; Left gives
  Move Forward the game's key back;
- on Player 1's Buttons, Return on Jump waits for a button, LB becomes its
  binding and is saved, while the menus keep their own; Left restores Y;
- LAN Games on Gameplay goes off and is saved;
- a volume changed on Audio is still set after Escape has left Options;
- Escape goes up one page at a time, then to the main menu.

Judged by GET /menu (rows, values, focus), the log and x2native.conf, with a
shot of each page.
"""

from __future__ import annotations

import re
import time

from live_cases_options_rows import boot_to_options, labels, row, setting
from live_harness import Case
from live_menu import (focused_label, key_to, open_options, options_page,
                       read_menu, wait_menu)

PLAYERS = ["player 1", "player 2", "player 3", "player 4"]


def value(case: Case, label: str) -> str:
    return str(row(read_menu(case), label).get("value") or "").lower()


def logged(case: Case, text: str, before: int, timeout: float = 10.0) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if case.log_text().count(text) > before:
            return True
        time.sleep(0.3)
    return False


def key(case: Case, name: str) -> None:
    case.http("/key?name=%s&hold=0.15" % name)
    time.sleep(0.8)


def host_key(case: Case, name: str) -> None:
    """A key as the window gets it, which is what a capture listens to."""
    case.http("/ui/key?name=%s" % name)
    time.sleep(0.8)


def pad(case: Case, button: str) -> None:
    case.http("/pad?button=%s&hold=0.15" % button)
    time.sleep(0.8)


def up(case: Case, label: str) -> None:
    """Escape, which must land on the row that opened the page."""
    key(case, "Escape")
    at = focused_label(read_menu(case))
    case.check("Escape goes back up to %s" % label, at == label, at)


def seats(case: Case) -> None:
    options_page(case, "controls")
    menu = read_menu(case)
    case.shot("controls")
    case.check("Controls lists the four players",
               [n for n in labels(menu) if n in PLAYERS] == PLAYERS,
               str(labels(menu)))
    tap = row(menu, "player 2").get("tap")
    case.check("Player 2 has a place on screen", bool(tap))
    if tap:
        case.http("/ui/click?x=%d&y=%d" % (tap["x"] * 1600, tap["y"] * 900))
        time.sleep(1.0)
    names = labels(read_menu(case))
    case.check("a click on Player 2 opens its page",
               {"keyboard", "controller", "keys", "buttons"} <= set(names),
               str(names))
    key_to(case, "keyboard")
    before = value(case, "keyboard")
    key(case, "Right")
    case.shot("player-2")
    case.check("Right on Keyboard gives the player one and saves it",
               value(case, "keyboard") != before
               and setting(case, "input.keyboard1.player") == "1",
               "%s -> %s, saved %r" % (before, value(case, "keyboard"),
                                       setting(case, "input.keyboard1.player")))
    key(case, "Left")
    up(case, "player 2")


def keys(case: Case) -> None:
    options_page(case, "player 1", "keys")
    case.shot("keys")
    names = labels(read_menu(case))
    case.check("Player 1's Keys opens", "move forward" in names, str(names))
    game_key = value(case, "move forward")
    key_to(case, "move forward")
    key(case, "Return")
    case.check("Return on Move Forward waits for a key",
               value(case, "move forward") == "press a key",
               value(case, "move forward"))
    case.shot("waiting")
    count = case.log_text().count("BINDING CAPTURE: keyboard 1 row 0 is now")
    host_key(case, "T")
    case.check("T becomes Move Forward and is saved",
               logged(case, "BINDING CAPTURE: keyboard 1 row 0 is now DIK 0x14",
                      count)
               and value(case, "move forward") == "t"
               and setting(case, "input.profile0.row0") != "",
               "shows %s, saved %r" % (value(case, "move forward"),
                                       setting(case, "input.profile0.row0")))
    case.check("neither T nor Return reached the menu",
               focused_label(read_menu(case)) == "move forward",
               focused_label(read_menu(case)))
    key(case, "Return")
    host_key(case, "Escape")
    case.check("Escape while waiting cancels and keeps the page",
               focused_label(read_menu(case)) == "move forward"
               and value(case, "move forward") == "t",
               "%s, shows %s" % (focused_label(read_menu(case)),
                                 value(case, "move forward")))
    key(case, "Left")
    case.check("Left gives Move Forward the game's key back",
               value(case, "move forward") == game_key,
               "%s, game's %s" % (value(case, "move forward"), game_key))
    up(case, "keys")


def buttons(case: Case) -> None:
    key_to(case, "buttons")
    key(case, "Return")
    case.shot("buttons")
    jump = "jump"
    game_button = value(case, jump)
    key_to(case, jump)
    key(case, "Return")
    pad(case, "leftshoulder")
    case.shot("jump-on-lb")
    saved = [line for line in (case.profile / "x2native.conf").read_text()
             .splitlines() if line.startswith("input.pad")]
    menus = [line for line in case.http("/input?controller=12")[1].decode().splitlines()
             if " Jump " in line]
    case.check("LB becomes Jump and is saved",
               value(case, jump) == "lb" and bool(saved),
               "shows %s, saved %s" % (value(case, jump), saved))
    case.check("and the menus keep the button they had",
               bool(menus) and all(re.search(r"\bpad\d:0x18\b", line) for line in menus),
               str(menus))
    key(case, "Left")
    case.check("Left restores Jump", value(case, jump) == game_button,
               "%s, game's %s" % (value(case, jump), game_button))
    up(case, "buttons")
    up(case, "player 1")
    up(case, "controls")


def lan_games(case: Case) -> None:
    options_page(case, "gameplay")
    key_to(case, "lan games")
    case.shot("lan-games")
    key(case, "Right")
    case.check("LAN Games goes off and is saved",
               value(case, "lan games") == "off"
               and setting(case, "network.lan_games") == "0",
               "shows %s, saved %r" % (value(case, "lan games"),
                                       setting(case, "network.lan_games")))
    up(case, "gameplay")


def volume(case: Case) -> None:
    options_page(case, "audio")
    before = row(read_menu(case), "effects volume").get("fill")
    key_to(case, "effects volume")
    key(case, "Left")
    changed = row(read_menu(case), "effects volume").get("fill")
    up(case, "audio")
    key(case, "Escape")
    menu = wait_menu(case, "main", 10)
    case.check("Escape on a topic returns to the main menu",
               menu.get("menu") == "main", str(menu.get("menu")))
    time.sleep(1.0)
    open_options(case)
    time.sleep(1.0)
    options_page(case, "audio")
    kept = row(read_menu(case), "effects volume").get("fill")
    case.check("the volume is still where it was put",
               changed is not None and changed != before and kept == changed,
               "%s -> %s, then %s" % (before, changed, kept))


def case_options_pages(case: Case) -> None:
    boot_to_options(case, "pages", ["video.mode=windowed", "video.width=1600",
                                    "video.height=900"],
                    env={"X2_VIRTUAL_PAD": "1"})
    # A controller plugged into this machine takes a slot before the virtual pad.
    for slot in range(6):
        case.http("/assignment?player=1&pad=%d" % slot)
    seats(case)
    keys(case)
    buttons(case)
    lan_games(case)
    volume(case)
