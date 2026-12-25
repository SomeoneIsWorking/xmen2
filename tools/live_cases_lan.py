"""Two instances on one machine play a LAN game."""
from __future__ import annotations

import json
import re
import time

from live_harness import Case
from live_menu import keyboard_into_gameplay


def lan(case: Case) -> str:
    return case.get_text("/lan") or ""


def wait_lan(case: Case, pattern: str, timeout: float) -> bool:
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if re.search(pattern, lan(case)):
            return True
        time.sleep(0.5)
    print("  /lan: %s" % lan(case))
    return False


def on_the_lan(case: Case) -> None:
    case.runtime_settings = [s for s in case.runtime_settings
                             if not s.startswith("lan.presence")]
    case.runtime_settings.append("lan.presence=1")


def lan_map(case: Case) -> str:
    found = re.search(r'map "([^"]*)"', lan(case))
    return found[1] if found else ""


def play_until_the_lobby_waits(host: Case, timeout: float) -> bool:
    """The host plays on, keys going down all the while, as its game leaves
    the level and walks the menus."""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if "director: start " in lan(host):
            return True
        for key in ("Return", "Down"):
            host.http("/key?name=%s&hold=0.2" % key)
            time.sleep(0.3)
    return False


def case_lan_join_untouched(host: Case) -> None:
    """A machine whose keys and pads were never used joins a running campaign:
    the host re-forms while its player keeps pressing keys, and both load the
    map the host was on, with a hero each."""
    host.options.pacing = "paced"
    guest = Case(host.name + "-guest", host.port + 1, host.options)
    try:
        host.prepare_profile(["boot.mode=continue"])
        host.seed_save("autosave0.save")
        on_the_lan(host)
        host.launch({})
        host.wait_control(60)
        keyboard_into_gameplay(host, 300)
        guest.prepare_profile([])
        on_the_lan(guest)
        guest.launch({})
        guest.wait_control(60)
        host.check("the guest hears the host",
                   wait_lan(guest, r'row "Join ', 60))
        campaign = lan_map(host)
        guest.http("/console?command=port_lan_join")
        host.check("the host's keys do not stop its lobby opening",
                   play_until_the_lobby_waits(host, 50))
        both = r"facts: map \"act.*session players 2"
        joined = wait_lan(guest, both, 180) and wait_lan(host, both, 60)
        host.check("both are in one session of two on a campaign map", joined,
                   "%s / %s" % (lan(host), lan(guest)))
        maps = [lan_map(host), lan_map(guest)]
        host.check("both are on the map the host was playing",
                   maps == [campaign, campaign],
                   "%s, was %s" % (maps, campaign))
        heroes = len(json.loads(guest.get_text("/party") or "{}")
                     .get("heroes", []))
        host.check("the guest has heroes in its world", heroes >= 2,
                   str(heroes))
        guest.shot("joined")
        host.shot("joined")
    finally:
        guest.shutdown()
