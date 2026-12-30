"""Live case: openSU hosts and joins a game with no menu on the way (plan 278).

`friend-from-opensu` plays openSU's side of its port socket for two copies on
fresh profiles, each in a network of its own (live_cases_friend.py). The first
is started to host and has a save; the second is started to join with the code
the first one gives. Neither is touched. Needs what `friend-by-code` needs.
"""

from __future__ import annotations

import json
import os
import socket
import sys
import tempfile
import time
from pathlib import Path

from live_cases_friend import INSIDE, GuestCase, two_networks
from live_cases_lan import lan_map, on_the_lan
from live_harness import Case, refuse


class OpenSu:
    """openSU's end of one port's socket."""

    def __init__(self, folder: str, name: str, start: dict) -> None:
        self.path = str(Path(folder) / name)
        self.start = start
        self.door = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.door.bind(self.path)
        self.door.listen(1)
        self.asked = 0
        self.read = b""
        self.line: socket.socket | None = None

    def env(self) -> dict[str, str]:
        return {"OPENSU_PORT_SOCKET": self.path}

    def greet(self) -> dict:
        self.door.settimeout(120)
        self.line = self.door.accept()[0]
        self.line.settimeout(180)
        return self.ask("hello", {"contracts": [1], "start": self.start})

    def ask(self, request: str, params: dict | None = None) -> dict:
        """The result, or the error, with what changed meanwhile passed over."""
        self.asked += 1
        asked = {"id": self.asked, "request": request, "params": params or {}}
        self.line.sendall(json.dumps(asked).encode() + b"\n")
        while True:
            while b"\n" not in self.read:
                got = self.line.recv(65536)
                if not got:
                    refuse("the game closed openSU's socket")
                self.read += got
            text, self.read = self.read.split(b"\n", 1)
            line = json.loads(text)
            if line.get("id") == self.asked:
                return line.get("result", line.get("error"))

    def until(self, states: tuple[str, ...], timeout: float, needs: str = "") -> dict:
        """What it says of its online game once that is one of `states`."""
        deadline = time.monotonic() + timeout
        said: dict = {}
        while time.monotonic() < deadline:
            now = self.ask("online")
            if now != said:
                shown = {**now, "code": "(a code)"} if "code" in now else now
                print("  %s: %s" % (Path(self.path).name, shown))
                said = now
            if now.get("state") in states and (not needs or needs in now):
                break
            time.sleep(0.5)
        return said


def case_friend_from_opensu(host: Case) -> None:
    if os.environ.get(INSIDE) is None:
        os.execvpe("unshare", ["unshare", "-Urn", sys.executable, *sys.argv],
                   {**os.environ, INSIDE: "1"})
    host.options.pacing = "paced"
    holder = two_networks()
    guest = GuestCase(host, holder)
    with tempfile.TemporaryDirectory(prefix="opensu-") as folder:
        try:
            for case in (host, guest):
                case.prepare_profile(["boot.mode=normal", "video.mode=windowed",
                                      "video.width=1280", "video.height=720"])
                on_the_lan(case)
            host.seed_save("autosave0.save")
            hosting = OpenSu(folder, "host", {"play": "host"})
            host.launch(hosting.env())
            hello = hosting.greet()
            host.check("it takes the start to host", "refused" not in hello, str(hello))
            told = hosting.until(("waiting", "ended"), 60, "code")
            if "code" not in told:
                refuse("no code to give: %s" % told)
            joining = OpenSu(folder, "friend", {"play": "join", "code": told["code"]})
            runner, host.options.runner = host.options.runner, guest.enter
            guest.launch(joining.env())
            host.options.runner = runner
            hello = joining.greet()
            host.check("it takes the start to join", "refused" not in hello, str(hello))
            there = joining.until(("playing", "ended"), 240)
            here = hosting.until(("playing", "ended"), 60)
            host.check("both say two are playing",
                       (here.get("state"), here.get("players"), there.get("state"),
                        there.get("players")) == ("playing", 2, "playing", 2),
                       "%s / %s" % (here, there))
            host.check("both are in the saved level",
                       lan_map(host) == lan_map(guest) != "",
                       "%s / %s" % (lan_map(host), lan_map(guest)))
            time.sleep(3)
            host.shot("playing")
            guest.shot("playing")
            guest.shutdown()
            gone = hosting.until(("ended",), 60)
            host.check("the host is told that the game with the friend is over",
                       gone.get("state") == "ended", str(gone))
        finally:
            guest.shutdown()
            holder.kill()
