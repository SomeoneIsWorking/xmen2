"""Live cases for the render resolution (src/presentation/render_size.h).

`native-resolution` boots to the main menu five times:

- as a phone whose one window is its 2728x1264 display (`display.emulate`),
  with the default Native choice and then with 720p;
- borderless on this desktop at Native, from a fresh profile and from one
  holding a stale 1600x900, where the device must be the display's measured
  size (GetDeviceCaps' "real desktop mode" line, the same SDL measurement a
  shown window gets);
- in a desktop window of its stored size, then given another size, which
  the render size and the Options row follow.

Each run must create its D3D8 device at the resolved size with no retail
"Display failed!" revert, and the headless capture is that backbuffer. The
borderless runs open the game's Options and keep that shot, whose
Resolution row names the size rendered.
"""

from __future__ import annotations

import re
import struct
import time
from pathlib import Path

from live_harness import Case
from live_menu import open_options, options_page, read_menu, wait_menu

PHONE = (2728, 1264)


def png_size(path: Path) -> tuple[int, int]:
    data = path.read_bytes()[:24]
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        return (0, 0)
    return struct.unpack(">II", data[16:24])


def logged_size(case: Case, pattern: str) -> tuple[int, int]:
    found = re.search(pattern, case.log_text())
    return (int(found.group(1)), int(found.group(2))) if found else (0, 0)


def device_size(case: Case) -> tuple[int, int]:
    return logged_size(case, r"d3d8: CreateDevice .*? (\d+)x(\d+) fmt")


def boot(case: Case, run: str, conf: list[str], emulate: str = "") -> None:
    case.shutdown()
    case.prepare_profile(["boot.mode=normal", *conf])
    if emulate:
        case.runtime_settings.append("display.emulate=" + emulate)
    case.launch({"X2_FILES": "1"})
    case.wait_control(60)
    case.check("%s: main menu opened" % run,
               case.wait_log("menus/main.pkgb", 300))
    time.sleep(3.0)


def judge(case: Case, run: str, expected: tuple[int, int],
          slack: int = 0) -> None:
    """`slack`: how far the window's own size may be off, for an emulated
    display on a scaled one, whose windows are whole points."""
    shot = case.shot(run)
    (case.dir.parent / ("%s.png" % run)).write_bytes(shot.read_bytes())
    case.check("%s: D3D8 device created at %dx%d" % (run, *expected),
               device_size(case) == expected, str(device_size(case)))
    case.check("%s: backbuffer capture is %dx%d" % (run, *expected),
               all(abs(got - want) <= slack
                   for got, want in zip(png_size(shot), expected, strict=False)),
               str(png_size(shot)))
    case.check("%s: retail accepted the mode" % run,
               "Display failed" not in case.log_text())


def options_shot(case: Case, run: str, size: tuple[int, int]) -> None:
    wait_menu(case, "main", 120)
    open_options(case)
    time.sleep(1.5)
    options_page(case, "video")
    menu = read_menu(case)
    shot = case.shot(run + "-options")
    (case.dir.parent / ("%s-options.png" % run)).write_bytes(shot.read_bytes())
    value = next((r.get("value", "") for r in menu.get("rows", [])
                  if r["label"].lower() == "resolution"), "")
    case.check("%s: the Resolution row names the size rendered" % run,
               value == "Auto (%dx%d)" % size, value)


def borderless(case: Case, run: str, conf: list[str]) -> None:
    boot(case, run, ["video.mode=borderless", *conf])
    display = logged_size(case, r"GetDeviceCaps answering from SDL's real "
                                r"desktop mode: (\d+)x(\d+)")
    case.check("%s: the display was measured, not assumed" % run,
               display != (0, 0), str(display))
    case.check("%s: the seed published Auto at the display size" % run,
               "video %dx%d (Auto)" % display in case.log_text())
    judge(case, run, display)
    options_shot(case, run, display)


def case_native_resolution(case: Case) -> None:
    boot(case, "phone-native", ["video.mode=windowed"], "%dx%d" % PHONE)
    case.check("phone-native: the seed published Auto",
               "video 2728x1264 (Auto)" in case.log_text())
    judge(case, "phone-native", PHONE, slack=2)

    boot(case, "phone-720", ["video.mode=windowed", "video.resolution=720"],
         "%dx%d" % PHONE)
    judge(case, "phone-720", (1554, 720), slack=2)

    borderless(case, "borderless-fresh", [])
    borderless(case, "borderless-stale", ["video.width=1600",
                                          "video.height=900"])

    boot(case, "desktop-windowed", ["video.mode=windowed",
                                    "video.width=1280", "video.height=720"])
    judge(case, "desktop-windowed", (1280, 720))
    # Sized in points, as a desktop does: on a scaled display the pixels are
    # that many times the display's density.
    case.http("/ui/resize?w=600&h=340")
    time.sleep(2.0)
    shot = case.shot("desktop-resized")
    (case.dir.parent / "desktop-resized.png").write_bytes(shot.read_bytes())
    size = png_size(shot)
    case.check("desktop-windowed: a resized window is rendered at its size",
               size != (1280, 720) and size[0] >= 640
               and abs(size[0] / size[1] - 600 / 340) < 0.01, str(size))
    options_shot(case, "desktop-resized", size)
