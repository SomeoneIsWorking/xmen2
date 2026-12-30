"""The in-game bug report (src/diagnostics/bug_report_session.cpp): F8 in a
level holds the game and opens the shared form over it, the form saves a
bug-report/1 folder, and the game runs on.

The case drives F8 through the host event path (/ui/key), keeps the form open
past the 30 s wait watchdog (guest time is held, so no wait sees it), fills
and saves it over /bugreport, then checks a cancelled report leaves nothing.
The report it saved is removed again: the folder is the player's feedback
inbox, and a case's report is not feedback.
"""
from __future__ import annotations

import json
import shutil
import time
from pathlib import Path

from live_harness import Case
from live_menu import keyboard_into_gameplay

SUMMARY = "live case bug-report"


def bug_report_state(case: Case) -> dict:
    return json.loads(case.get_text("/bugreport"))


def wait_bug_report(case: Case, want: str, timeout: float) -> dict:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        state = bug_report_state(case)
        if state["state"] == want:
            return state
        time.sleep(0.3)
    return bug_report_state(case)


def case_bug_report(case: Case) -> None:
    case.prepare_profile(["boot.mode=continue"])
    case.seed_save("autosave0.save")
    case.launch({"X2_FILES": "1"})
    case.wait_control(60)
    menu = keyboard_into_gameplay(case, 300)
    case.check("the run reached gameplay", menu.get("active") is False,
               str(menu.get("menu")))
    case.http("/ui/key?name=F8")
    state = wait_bug_report(case, "open", 20)
    case.check("F8 opened the report form", state["state"] == "open",
               str(state))
    if state["state"] != "open":
        return
    time.sleep(35)  # past the wait watchdog's 30 s
    case.http("/bugreport?summary=" + SUMMARY.replace(" ", "+")
              + "&description=filled+over+the+control+channel")
    time.sleep(1)
    case.shot("form")
    case.http("/bugreport?save=1")
    state = wait_bug_report(case, "saved", 20)
    time.sleep(1)
    case.shot("saved")
    case.http("/bugreport?close=1")
    state = wait_bug_report(case, "idle", 20)
    case.check("the report saved", state["last_outcome"] == "saved",
               str(state))
    folder = Path(state["last_saved"]) if state["last_saved"] else None
    files = (sorted(p.name for p in folder.iterdir())
             if folder and folder.is_dir() else [])
    case.check("the folder has report.json, README.md, the screenshot, the "
               "last seconds, the run log, the save and the settings",
               {"report.json", "README.md", "screen.png", "recording.avi", "run.log",
                "autosave0.save", "x2native.conf"} <= set(files), str(files))
    report = (json.loads((folder / "report.json").read_text())
              if folder and (folder / "report.json").is_file() else {})
    facts = {fact["name"]: fact["value"] for fact in report.get("facts", [])}
    case.check("its summary is the typed one",
               report.get("summary") == SUMMARY, str(report.get("summary")))
    case.check("it names the map the party is on",
               facts.get("map", "").lower().startswith("maps/"),
               str(facts.get("map")))
    case.check("it has a reproduction command",
               "boot.mode=continue" in report.get("reproduction", {}).get(
                   "command", ""))
    time.sleep(3)
    code, _ = case.http("/party")
    case.check("the game runs again (the guest answers /party)", code == 200,
               str(code))
    root = folder.parent if folder else None
    if folder and folder.is_dir() and report.get("summary") == SUMMARY:
        shutil.copytree(folder, case.dir / "report")
        shutil.rmtree(folder)
    before = set(root.iterdir()) if root and root.is_dir() else set()
    case.http("/bugreport?open=1")
    wait_bug_report(case, "open", 20)
    case.http("/bugreport?cancel=1")
    state = wait_bug_report(case, "idle", 20)
    after = set(root.iterdir()) if root and root.is_dir() else set()
    case.check("a cancelled report leaves no folder",
               state["last_outcome"] == "cancelled" and after == before,
               "%s %s" % (state, sorted(str(p) for p in after - before)))
    log = case.log_text()
    case.check("no wait watchdog fired while the game was held",
               "has waited 30 seconds" not in log, "")
