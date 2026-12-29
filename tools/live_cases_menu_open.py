"""Live case that records what opening the menus costs (issue #277).

`menu-open` continues the seeded save and opens the X-Men menu and Options
three times over. The frame thread is sampled across each opening; the reports
(`samples-<menu>-<n>.txt`, for tools/jit_map_profile.py with the run's
`jit.map`) and the run log's slow frames say what the stall is made of. Judged
only on the menus having opened: the figures are for reading, not for passing.
"""

from __future__ import annotations

import re
import time

from live_cases_options_pages import key
from live_harness import Case
from live_menu import (key_to, keyboard_into_gameplay, read_menu,
                       wait_menu)

OPENINGS = 3


def slow_frames(case: Case, since: int) -> list[str]:
    return re.findall(r"gpu: frame (\d+ took \d+ ms)", case.log_text()[since:])


def sampled(case: Case, name: str, turn: int, menu: str) -> None:
    since = len(case.log_text())
    case.http("/performance/sample?hz=1000&n=20000")
    case.http("/key?name=%s&hold=0.15" % ("Escape" if menu == "pda" else "Return"))
    opened = wait_menu(case, menu, 15)
    time.sleep(1.0)
    report = case.get_text("/performance/sample")
    (case.dir / ("samples-%s-%d.txt" % (name, turn))).write_text(report)
    case.check("%s opens (%d)" % (name, turn), opened.get("menu") == menu
               or read_menu(case).get("menu") == menu,
               "slow frames: %s" % (slow_frames(case, since) or "none"))


def case_menu_open(case: Case) -> None:
    case.prepare_profile(["boot.mode=continue", "video.mode=windowed",
                          "video.width=1600", "video.height=900"])
    case.runtime_settings.append("jit.map=%s" % (case.dir / "jit.map"))
    case.seed_save("autosave0.save")
    case.launch({})
    case.wait_control(60)
    case.wait_log("BOOT PLAYER:", 200)
    keyboard_into_gameplay(case, 200)
    for turn in range(1, OPENINGS + 1):
        sampled(case, "pda", turn, "pda")
        key_to(case, "options")
        sampled(case, "options", turn, "options")
        for _ in range(2):
            key(case, "Escape")
            time.sleep(1.0)
