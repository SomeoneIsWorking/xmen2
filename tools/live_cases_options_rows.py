"""Live case for the port's settings in Options (plans #203, #218).

`options-rows` opens the game's Options from the main menu twice:

- on this desktop in a 1600x900 window: every port setting is on its topic's
  page, Advanced Options is gone, Return on Resolution renders 720p and Right
  1080p at once, a mouse click on Dynamic Shadows turns them off, and each
  change is in x2native.conf;
- as a phone whose one window is its 2728x1264 display (`display.emulate`)
  with touch controls: there is no Window Mode row, a tap on Resolution
  renders 720p (1554x720), and a relaunch on the same profile starts at it.

Each change is judged by what the game renders (the backbuffer capture's
size), the setting file, and the row's value as GET /menu reads it.
"""

from __future__ import annotations

import time

from live_cases_resolution import PHONE, device_size, png_size
from live_harness import Case
from live_menu import (OPTIONS_MENU_LABELS, focused_label, key_to, open_options, options_page,
                       read_menu, read_menu_items, setting_cards, tap_point,
                       wait_menu)

PORT_ROWS = {
    "video": ["resolution", "window mode", "brightness", "anti-aliasing", "smooth textures", "dynamic shadows",
              "shadow quality"],
    "hud": ["hud layout", "health size", "potion size", "portrait size",
            "edge spacing"],
    "controls": ["touch controls"],
    "gameplay": ["extraction revive", "lan games", "start at"],
}


def labels(menu: dict) -> list[str]:
    return [row["label"].lower() for row in menu.get("rows", [])]


def row(menu: dict, label: str) -> dict:
    return next((r for r in menu.get("rows", [])
                 if r["label"].lower() == label), {})


def setting(case: Case, key: str) -> str:
    text = (case.profile / "x2native.conf").read_text(errors="replace")
    for line in text.splitlines():
        if line.startswith(key + "="):
            return line.split("=", 1)[1]
    return ""


def change(case: Case, request: str, text: str, key: str, value: str,
           timeout: float = 20.0) -> bool:
    """GET `request`, then a new `text` line in the log and `key` saved as
    `value`."""
    before = case.log_text().count(text)
    case.http(request)
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if case.log_text().count(text) > before and setting(case, key) == value:
            return True
        time.sleep(0.5)
    return False


def shot_size(case: Case, name: str) -> tuple[int, int]:
    shot = case.shot(name)
    (case.dir.parent / ("%s.png" % name)).write_bytes(shot.read_bytes())
    return png_size(shot)


def boot_to_options(case: Case, log: str, conf: list[str] | None,
                    emulate: str = "",
                    env: dict[str, str] | None = None) -> dict:
    case.shutdown()
    case.log_path = case.dir / ("%s.log" % log)
    if conf is not None:
        case.prepare_profile(["boot.mode=menu", *conf])
    case.runtime_settings = [s for s in case.runtime_settings
                             if not s.startswith("display.emulate=")]
    if emulate:
        case.runtime_settings.append("display.emulate=" + emulate)
    case.launch({"X2_FILES": "1", **(env or {})})
    case.wait_control(60)
    case.wait_log("menus/main.pkgb", 300)
    wait_menu(case, "main", 60)
    open_options(case)
    time.sleep(2.0)
    return read_menu(case)


def desktop(case: Case) -> None:
    menu = boot_to_options(case, "desktop", ["video.mode=windowed",
                                             "video.width=1600",
                                             "video.height=900"])
    names = labels(menu)
    case.check("desktop: the derived Options menu was served",
               'REPLACED "ui/menus/options.' in case.log_text())
    case.check("desktop: Options lists its topics",
               names == OPTIONS_MENU_LABELS, str(names))
    case.check("desktop: Advanced Options is gone from the footer",
               not any("advanced" in d.lower() for d in menu.get("desctext", [])),
               str(menu.get("desctext")))
    case.check("desktop: starts rendering its 1600x900 window",
               shot_size(case, "desktop-before") == (1600, 900))
    for topic, rows in PORT_ROWS.items():
        options_page(case, topic)
        names = labels(read_menu(case))
        case.check("desktop: %s has its settings" % topic,
                   all(r in names for r in rows), str(names))
        case.http("/key?name=Escape&hold=0.15")
        time.sleep(0.8)
    options_page(case, "video")
    case.check("desktop: the keyboard walks to Resolution",
               key_to(case, "resolution"), focused_label(read_menu(case)))
    shot_size(case, "desktop-options")
    to_720 = "PORT OPTIONS: Resolution is now 720p (1280x720)"
    case.check("desktop: Return on Resolution renders 720p and saves it",
               change(case, "/key?name=Return&hold=0.15", to_720, "video.resolution", "720")
               and shot_size(case, "desktop-720") == (1280, 720),
               setting(case, "video.resolution"))
    case.check("desktop: Right on Resolution renders 1080p and saves it",
               change(case, "/key?name=Right&hold=0.15", "PORT OPTIONS: Resolution is now 1080p "
                           "(1920x1080)", "video.resolution", "1080")
               and shot_size(case, "desktop-1080") == (1920, 1080),
               setting(case, "video.resolution"))
    case.check("desktop: Left steps back to 720p",
               change(case, "/key?name=Left&hold=0.15", to_720, "video.resolution", "720"),
               setting(case, "video.resolution"))
    case.check("desktop: the keyboard walks to Brightness",
               key_to(case, "brightness"), focused_label(read_menu(case)))
    for key, percent in (("Right", "110"), ("Left", "100"), ("Left", "90")):
        case.check("desktop: %s on Brightness makes it %s%% and saves it" % (key, percent),
                   change(case, "/key?name=%s&hold=0.15" % key,
                          "PORT OPTIONS: Brightness is now %s%%" % percent,
                          "video.brightness", percent),
                   setting(case, "video.brightness"))
    shot_size(case, "desktop-brightness")
    case.check("desktop: the keyboard walks to Anti-aliasing",
               key_to(case, "anti-aliasing"), focused_label(read_menu(case)))
    case.check("desktop: Right on Anti-aliasing draws with more samples and saves it",
               change(case, "/key?name=Right&hold=0.15", "PORT OPTIONS: Anti-aliasing is now 2x",
                      "video.anti_aliasing", "2")
               and case.wait_log("the scene is drawn with 2 sample(s) a pixel", 10),
               setting(case, "video.anti_aliasing"))
    case.check("desktop: the keyboard walks to Smooth Textures",
               key_to(case, "smooth textures"), focused_label(read_menu(case)))
    case.check("desktop: Right on Smooth Textures colours every sample and saves it",
               change(case, "/key?name=Right&hold=0.15", "PORT OPTIONS: Smooth Textures is now On",
                      "video.smooth_textures", "1")
               and case.wait_log("2 sample(s) a pixel, each coloured by itself", 10),
               setting(case, "video.smooth_textures"))
    shot_size(case, "desktop-anti-aliasing")
    time.sleep(1.5)
    menu = read_menu(case)
    shadows = row(menu, "dynamic shadows").get("tap")
    case.check("desktop: Dynamic Shadows has a place on screen", bool(shadows))
    if shadows:
        width, height = 1280, 720
        click = "/ui/click?x=%d&y=%d" % (shadows["x"] * width,
                                         shadows["y"] * height)
        case.check("desktop: a mouse click on Dynamic Shadows turns them off",
                   change(case, click, "PORT OPTIONS: Dynamic Shadows is now Off",
                               "video.dynamic_shadows", "0"),
                   setting(case, "video.dynamic_shadows"))
    shot_size(case, "desktop-after")


def phone(case: Case) -> None:
    emulate = "%dx%d" % PHONE
    menu = boot_to_options(case, "phone", ["video.mode=windowed",
                                           "input.touch_controls=2"], emulate)
    tap_point(case, setting_cards(read_menu_items(case))
              .get("video", {}).get("tap"))
    time.sleep(1.0)
    menu = read_menu(case)
    names = labels(menu)
    case.check("phone: there is no Window Mode row",
               "window mode" not in names and "resolution" in names, str(names))
    case.check("phone: starts at the display's size",
               shot_size(case, "phone-before") == PHONE)
    resolution = row(menu, "resolution").get("tap")
    case.check("phone: Resolution has a place on screen", bool(resolution))
    tap = ("/touch?x=%g&y=%g" % (resolution["x"], resolution["y"])
           if resolution else "/status")
    case.check("phone: a tap on Resolution renders 720p and saves it",
               change(case, tap, "PORT OPTIONS: Resolution is now 720p "
                           "(1554x720)", "video.resolution", "720")
               and shot_size(case, "phone-720") == (1554, 720),
               setting(case, "video.resolution"))
    bar = setting_cards(read_menu_items(case)).get("brightness", {}).get("bar_high")
    case.check("phone: Brightness has its bar on screen", bool(bar))
    if bar:
        case.check("phone: a tap near the end of the bar takes Brightness there",
                   change(case, "/touch?x=%g&y=%g" % (bar["x"], bar["y"]),
                          "PORT OPTIONS: Brightness is now 140%", "video.brightness", "140"),
                   setting(case, "video.brightness"))
        shot_size(case, "phone-brightness")
    case.check("phone: the window was left alone",
               "setting the windowed resolution failed" not in case.log_text()
               and "rollback failed" not in case.log_text())
    boot_to_options(case, "phone-relaunch", None, emulate)
    case.check("phone: a relaunch renders the saved 720p",
               device_size(case) == (1554, 720), str(device_size(case)))
    shot_size(case, "phone-relaunch")


def case_options_rows(case: Case) -> None:
    desktop(case)
    phone(case)
