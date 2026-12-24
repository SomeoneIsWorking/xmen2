"""Live case for the Updates page of Options (plan #246).

`updates-page` gives the game a release server on this computer with version
99.0.0. The page's row asks it, says that this developer build is not
replaced, and shows the release's notes; the main menu names the version;
Look by Itself goes off and is saved.
"""

from __future__ import annotations

import sys
import time
from pathlib import Path

from live_cases_options_rows import boot_to_options, row, setting
from live_harness import Case
from live_menu import key_to, options_page, read_menu, wait_menu
from shared_dir import shared_dir

NOTES = """## New

- **Act 3's military base loads.** Before, the game stopped with an error there and Act 3 could not go on.
- **Busy fights no longer crackle.** When many sounds play at once, they are turned down together.
- **Options**: the page names stand clear of their frame.
"""


def local_release():
    folder = shared_dir("self-update", "tools/local_release.py")
    sys.path.insert(0, str(Path(folder) / "tools"))
    import local_release as module

    server = module.Server("SomeoneIsWorking/xmen2", NOTES)
    server.version = "99.0.0"
    server.files = {"X-Men-Legends-II-x86_64.AppImage": b"package"}
    return server


def case_updates_page(case: Case) -> None:
    server = local_release()
    case.options.extra_settings.append("update.api=" + server.address)
    boot_to_options(case, "updates", ["video.mode=windowed", "video.width=1600",
                                      "video.height=900"])
    options_page(case, "updates")
    case.shot("updates")
    menu = read_menu(case)
    case.check("nothing was asked by a developer build", server.asked == 0
               and row(menu, "new version").get("value") == "Check Now",
               "%d, %s" % (server.asked, row(menu, "new version").get("value")))
    key_to(case, "new version")
    case.http("/key?name=Return&hold=0.15")
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline and server.asked == 0:
        time.sleep(0.2)
    time.sleep(1.5)
    shown = str(row(read_menu(case), "new version").get("value"))
    case.shot("found")
    case.check("the row asked, and a developer build is not replaced",
               server.asked == 1 and shown == "Check Again",
               "asked %d times, shows %s" % (server.asked, shown))
    key_to(case, "look by itself")
    case.http("/key?name=Right&hold=0.15")
    time.sleep(1.0)
    case.check("Look by Itself goes off and is saved",
               setting(case, "update.check") == "0", setting(case, "update.check"))
    for _ in range(2):
        case.http("/key?name=Escape&hold=0.15")
        time.sleep(1.0)
    menu = wait_menu(case, "main", 10)
    time.sleep(1.5)
    case.shot("main")
    case.check("the main menu is back", menu.get("menu") == "main", str(menu.get("menu")))
