"""Live case: the reported heroes' costumes, for looking at (issue #270).

`hero-skins` continues the autosave and puts Rogue's and Iceman's skins on the
party four at a time through the retail `setSkin`, with a shot of each four.
"""
from __future__ import annotations

import time
import urllib.parse

from live_harness import Case
from live_menu import keyboard_into_gameplay

SKINS = (("0701", "0702", "0703", "0801"), ("0802", "0803", "0805", "0820"),
         ("0824", "0801", "0703", "0701"))


def case_hero_skins(case: Case) -> None:
    case.prepare_profile(["boot.mode=continue"])
    case.seed_save("autosave0.save")
    case.launch({"X2_FILES": "1"})
    case.wait_control(60)
    menu = keyboard_into_gameplay(case, 300)
    case.check("Continue reached gameplay", menu.get("active") is False,
               str(menu.get("menu")))
    for number, four in enumerate(SKINS, 1):
        for hero, skin in enumerate(four, 1):
            code = 'setSkin("_HERO%d_", "%s")' % (hero, skin)
            case.http("/script?text=" + urllib.parse.quote(code))
        time.sleep(4)
        case.shot("skins-%d" % number)
        case.http("/key?name=s&hold=0.6")
        time.sleep(1.5)
        case.shot("skins-%d-front" % number)
    for skin in sorted({skin for four in SKINS for skin in four}):
        case.check("skin %s was loaded" % skin,
                   case.wait_log("actors/%s.igb" % skin, 5))
