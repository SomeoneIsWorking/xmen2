"""Live case for which device plays for whom (plan #266).

`devices` continues the seeded save with one controller plugged in, plays as
player 1 on the keyboard, and:

- Start on the controller puts the question up, which takes the keyboard's and
  the controller's buttons away from the game; B takes it down and nobody has
  joined;
- Start and a click on Join, the lit row after a push down, join player 2 with
  it, who is then in the game;
- in play, Options > Controls > Devices lists the controller as Player 2's and
  the first keyboard as Player 1's, and the ring of rows goes over the listed
  ones only;
- a held button on the controller lights its row (shot);
- Right on the controller's row gives it to player 3 and saves it.

Judged by the log's DEVICES lines, GET /menu, GET /input's resolved players and
x2native.conf, with a shot of each step.
"""

from __future__ import annotations

import time

from live_cases_options_pages import key, logged, pad, value
from live_harness import Case
from live_menu import (focused_label, key_to, keyboard_into_gameplay,
                       options_page, read_menu, wait_menu)

PAD_ID = "x2-test-pad-0001"


def resolved(case: Case) -> str:
    for line in case.get_text("/input?controller=0").splitlines():
        if "resolved players" in line:
            return line.strip()
    return ""


def shown(case: Case) -> list[tuple[str, str]]:
    return [(str(r.get("label") or "").lower(), str(r.get("value") or "").lower())
            for r in read_menu(case).get("rows", [])
            if str(r.get("name") or "").startswith("port_option_device_")
            and r.get("tap")
            # A row no device has yet keeps its own words and is not drawn.
            and not str(r.get("label") or "").lower().startswith("device ")]


def question(case: Case) -> None:
    asked = case.log_text().count("asks whether to go on as player 1")
    pad(case, "start")
    case.check("Start on the controller asks who plays with it",
               logged(case, "asks whether to go on as player 1", asked))
    case.shot("question")
    pad(case, "b")
    time.sleep(1.0)
    case.shot("cancelled")
    case.check("B takes the question away and nobody joins",
               case.log_text().count(" joins as player ") == 0
               and "P2=%s" % PAD_ID not in resolved(case), resolved(case))
    asked = case.log_text().count("asks whether to go on as player 1")
    pad(case, "start")
    logged(case, "asks whether to go on as player 1", asked)
    # The virtual pad has no d-pad.
    case.http("/pad?axis=lefty&value=1&hold=0.15")
    time.sleep(0.8)
    case.shot("join-lit")
    joined = case.log_text().count(" joins as player 2")
    # Low on the row, where the game without room between its rows has Cancel.
    case.http("/ui/click?x=500&y=316&phase=down")
    time.sleep(0.2)
    case.http("/ui/click?x=500&y=316&phase=up")
    time.sleep(1.0)
    case.check("a click on Join puts the controller in player 2's hands",
               logged(case, " joins as player 2", joined)
               and "P2=%s" % PAD_ID in resolved(case), resolved(case))
    time.sleep(2.0)
    case.shot("joined")


def page(case: Case) -> None:
    key(case, "Escape")
    wait_menu(case, "pda", 15)
    key_to(case, "options")
    key(case, "Return")
    time.sleep(2.0)
    options_page(case, "controls", "devices")
    rows = shown(case)
    case.shot("devices")
    pads = [r for r in rows if not r[0].startswith("keyboard")]
    case.check("Devices lists the controller as Player 2's and the keyboard as "
               "Player 1's",
               len(pads) == 1 and pads[0][1] == "player 2"
               and ("keyboard 1", "player 1") in rows, str(rows))
    if not pads:
        return
    first = focused_label(read_menu(case))
    key(case, "Up")
    last = focused_label(read_menu(case))
    key(case, "Down")
    case.check("Up from the first row goes to the last listed one, and Down back",
               last == rows[-1][0] and focused_label(read_menu(case)) == first,
               "%s, %s, %s" % (first, last, focused_label(read_menu(case))))
    case.http("/pad?button=rightstick&hold=3")
    time.sleep(0.6)
    case.shot("lit")
    time.sleep(3.0)
    controller = pads[0][0]
    key_to(case, controller)
    key(case, "Right")
    time.sleep(1.0)
    saved = (case.profile / "x2native.conf").read_text().splitlines()
    case.check("Right gives the controller to player 3 and saves it",
               value(case, controller) == "player 3"
               and "P3=%s" % PAD_ID in resolved(case)
               and any(line.endswith(".player=2") and "controller" in line
                       for line in saved),
               "shows %s; %s" % (value(case, controller), resolved(case)))
    case.shot("player-3")


def case_devices(case: Case) -> None:
    case.prepare_profile(["boot.mode=continue", "video.mode=windowed",
                          "video.width=1600", "video.height=900"])
    case.seed_save("autosave0.save")
    case.launch({"X2_VIRTUAL_PAD": "1", "X2_VIRTUAL_PAD_ID": PAD_ID})
    case.wait_control(60)
    case.wait_log("BOOT PLAYER:", 200)
    keyboard_into_gameplay(case, 200)
    question(case)
    page(case)
