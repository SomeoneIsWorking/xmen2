"""Live case: two players who met by code are in one game (issue #269).

`friend-by-code` runs two copies on fresh profiles, each in a network of its
own with only a route between them, as two homes have. Both go through Play
Online into the lobby. The first makes a code and the second enters it; then
the first hosts a new game and the second presses nothing. Needs `unshare`,
`nsenter`, `ip` and `curl`.
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import time

from live_cases_lan import on_the_lan, wait_lan
from live_harness import Case, refuse
from live_menu import menu_row, read_menu, wait_menu

WIDTH, HEIGHT = 1280, 720
INSIDE = "X2_LIVE_OWN_NETWORK"
HOST_ADDRESS, GUEST_ADDRESS = "10.77.0.1", "10.88.0.2"


def ip(*args: str) -> None:
    subprocess.run(["ip", *args], check=True)


def two_networks() -> subprocess.Popen:
    """This process alone in the host's network, and a process that holds the
    guest's open; a cable between them that carries no broadcast on."""
    holder = subprocess.Popen(["unshare", "-n", "sleep", "3600"])
    own = os.readlink("/proc/self/ns/net")
    while os.readlink("/proc/%d/ns/net" % holder.pid) == own:
        time.sleep(0.05)
    there = ["nsenter", "-t", str(holder.pid), "-n", "ip"]
    ip("link", "set", "lo", "up")
    ip("link", "add", "cable", "type", "veth", "peer", "name", "cable", "netns",
       str(holder.pid))
    ip("addr", "add", HOST_ADDRESS + "/24", "dev", "cable")
    ip("link", "set", "cable", "up")
    ip("route", "add", "default", "dev", "cable")
    for args in (["link", "set", "lo", "up"],
                 ["addr", "add", GUEST_ADDRESS + "/24", "dev", "cable"],
                 ["link", "set", "cable", "up"],
                 ["route", "add", "default", "dev", "cable"]):
        subprocess.run([*there, *args], check=True)
    return holder


class GuestCase(Case):
    """A copy in the other network, whose control port is only there."""

    def __init__(self, host: Case, holder: subprocess.Popen) -> None:
        super().__init__(host.name + "-guest", host.port + 1, host.options)
        self.enter = ("nsenter", "-t", str(holder.pid), "-n")

    def http(self, path: str, timeout: float = 30.0) -> tuple[int, bytes]:
        done = subprocess.run(
            [*self.enter, "curl", "-s", "-g", "-m", str(timeout), "-w",
             "%{stderr}%{http_code}",
             "http://127.0.0.1:%d%s" % (self.port, path)],
            capture_output=True)
        code = done.stderr[-3:]
        return (int(code) if code.isdigit() else 0), done.stdout


def click(case: Case, label: str, leads_to: str) -> bool:
    """A click on the row `label`, again while its menu stays: the first one
    may only light the row."""
    for _ in range(4):
        menu = read_menu(case)
        row = menu_row(menu, label)
        if not row:
            return menu.get("menu") == leads_to
        x, y = row["tap"]["x"] * WIDTH, row["tap"]["y"] * HEIGHT
        for phase in ("down", "up"):
            case.http("/ui/click?x=%d&y=%d&phase=%s" % (x, y, phase))
            time.sleep(0.12)
        if wait_menu(case, leads_to, 3).get("menu") == leads_to:
            time.sleep(1.0)
            return True
    return False


def to_the_lobby(case: Case) -> bool:
    wait_menu(case, "main", 200)
    return (click(case, "play online", "online")
            and click(case, "ready", "campaign_lobby"))


def code_of(host: Case) -> str:
    host.http("/lan?invite=1")
    deadline = time.monotonic() + 40
    while time.monotonic() < deadline:
        found = re.search(r"code: ([A-Z0-9 -]+)", host.get_text("/lan"))
        if found:
            return found[1].replace(" ", "")
        time.sleep(0.5)
    return ""


def case_friend_by_code(host: Case) -> None:
    if os.environ.get(INSIDE) is None:
        os.execvpe("unshare", ["unshare", "-Urn", sys.executable, *sys.argv],
                   {**os.environ, INSIDE: "1"})
    host.options.pacing = "paced"
    holder = two_networks()
    guest = GuestCase(host, holder)
    try:
        for case in (host, guest):
            case.prepare_profile(["boot.mode=menu", "video.mode=windowed",
                                  "video.width=%d" % WIDTH,
                                  "video.height=%d" % HEIGHT])
            on_the_lan(case)
        host.launch({})
        runner, host.options.runner = host.options.runner, guest.enter
        guest.launch({})
        host.options.runner = runner
        for case in (host, guest):
            case.wait_control(60)
        host.check("both reach the online lobby",
                   to_the_lobby(host) and to_the_lobby(guest),
                   "%s / %s" % (read_menu(host).get("menu"),
                                read_menu(guest).get("menu")))
        code = code_of(host)
        if not code:
            refuse("the host has no code: " + host.get_text("/lan"))
        guest.http("/lan?code=" + code)
        met = wait_lan(host, r"friends: 10\.254", 60) and wait_lan(
            guest, r"friends: 10\.254", 60)
        host.check("the code connects them", met)
        time.sleep(1.5)
        host.shot("met")
        guest.shot("met")
        click(host, "host game", "game_options")
        host.shot("options")
        click(host, "post game", "host")
        host.check("the host's lobby opens",
                   wait_lan(host, r"presence: lobby", 40),
                   str(read_menu(host).get("menu")))
        host.check("the friend comes into the lobby by itself",
                   wait_lan(host, r"session players 2", 90),
                   guest.get_text("/lan"))
        host.shot("lobby")
        guest.shot("lobby")
        click(host, "start game", "")
        both = r'facts: map "act.*session players 2'
        host.check("both load the first level in one session",
                   wait_lan(host, both, 180) and wait_lan(guest, both, 60),
                   "%s / %s" % (host.get_text("/lan"), guest.get_text("/lan")))
        host.shot("playing")
        guest.shot("playing")
    finally:
        guest.shutdown()
        holder.kill()
