#!/usr/bin/env python3
"""Launch and drive a bounded live x2native run for one named scenario.

This is an agent-owned harness. It never invokes run.sh or tools/run.py: it
starts build/native/x2native DIRECTLY, on an isolated profile, with a
dedicated control port, and talks to that port itself rather than through
scratch/run/live.json.

    tools/live_case.py cutscene-skip          # Escape skips the tutorial scene
    tools/live_case.py cutscene-skip-early    # ... pressed in the camera-only pan
    tools/live_case.py boot-continue          # Boot=Continue reaches the saved map
    tools/live_case.py pad-late               # pad attached after start works
    tools/live_case.py pad-persisted          # stored controller0 id adopted
    tools/live_case.py extraction-off         # a pad does nothing for the party
    tools/live_case.py extraction-free        # a pad revives and refills the party
    tools/live_case.py extraction-paid        # near a pad, a request pays the total
    tools/live_case.py touch-use-prompt       # a tap on the use prompt uses
    tools/live_case.py touch-money            # the money notice clears the potions
                                              # (-4x3, -16x9, -20x9: other shapes;
                                              # -xp-16x9, -xp-20x9: an XP notice shares it)
    tools/live_case.py touch-cluster          # the action cluster laid out and tapped
                                              # (-16x9, -20x9, -21x9, -4x3, -tablet)
    tools/live_case.py touch-game-tip        # a Game Tip on touch, closed by a tap
    tools/live_case.py touch-conversation     # a conversation's responses tapped
                                              # (-4x3, -16x9, -20x9: other shapes)
    tools/live_case.py touch-cinematic        # a cinematic's lines tapped, its Skip offered
    tools/live_case.py touch-briefing         # a briefing's Skip button cancels it
                                              # (-20x9: a phone)
    tools/live_case.py combat-bench          # boss fight frame times, no JIT flush
    tools/live_case.py pickup-models         # drops listed with their model state
                                              # (-unloadable: money models fail)
    tools/live_case.py native-resolution      # Native is the output size; 720p is not
    tools/live_case.py friend-by-code         # two networks: a code, a hosted game, the friend in it
    tools/live_case.py friend-from-opensu     # two networks: openSU hosts one copy and joins it with the other
    tools/live_case.py lan-join-untouched     # two instances, the joiner with no key ever pressed
    tools/live_case.py script-lines           # 4- and 12-statement /script run in order

Every case prints PASS/FAIL evidence lines and exits 0 only on a full pass.
Artifacts (log, screenshots, profile) stay under
scratch/run/cases/<case>/<port>/, so concurrent runs on different ports never
share a profile or a log.
The run is killed BY PID at the end; nothing is left running.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from live_cases_boot import (
    case_boot_continue,
    case_foreign_libraries,
    case_translated_fonts,
    case_loading_bar,
    case_cutscene_skip,
    case_cutscene_skip_early,
    case_manual_continue,
)
from live_cases_pad import (
    case_deadzone_render,
    case_ranger_render,
    case_deadzone_water,
    case_pad_after_load,
    case_pad_team_heroes,
    case_pad_late,
    case_pad_persisted,
    case_stick_hitch,
    case_stick_travel,
    case_touch_pad,
)
from live_cases_combat import case_combat_bench
from live_cases_bug_report import case_bug_report
from live_cases_pickups import case_pickup_models, case_pickup_models_unloadable
from live_cases_extraction import (
    case_extraction_free,
    case_extraction_off,
    case_extraction_paid,
)
from live_cases_conversation import (BRIEFING_SHAPES, case_touch_briefing,
                                     case_conversation_skip,
                                     case_touch_cinematic,
                                     case_touch_conversation)
from live_cases_game_tip import case_touch_game_tip
from live_cases_script import case_script_lines
from live_cases_use_prompt import case_touch_use_prompt
from live_cases_touch_money import case_touch_money
from live_cases_touch_cluster import SHAPES as CLUSTER_SHAPES, case_touch_cluster
from live_cases_friend import case_friend_by_code
from live_cases_opensu import case_friend_from_opensu
from live_cases_hero_skins import case_hero_skins
from live_cases_lan import case_lan_join_untouched
from live_cases_resolution import case_native_resolution
from live_harness import BINARY, DEFAULT_PORT, Case, RunOptions, refuse

CASES = {
    "cutscene-skip": case_cutscene_skip,
    "loading-bar": case_loading_bar,
    "cutscene-skip-early": case_cutscene_skip_early,
    "boot-continue": case_boot_continue,
    "foreign-libraries": case_foreign_libraries,
    "translated-fonts": case_translated_fonts,
    "pad-late": case_pad_late,
    "touch-pad": case_touch_pad,
    "touch-use-prompt": case_touch_use_prompt,
    "touch-use-prompt-4x3": case_touch_use_prompt,
    "touch-use-prompt-16x9": case_touch_use_prompt,
    "touch-use-prompt-20x9": case_touch_use_prompt,
    "touch-use-prompt-xp-16x9": case_touch_use_prompt,
    "touch-use-prompt-xp-20x9": case_touch_use_prompt,
    "touch-money": case_touch_money,
    "touch-money-20x9": case_touch_money,
    "touch-game-tip": case_touch_game_tip,
    "touch-game-tip-720": case_touch_game_tip,
    "touch-conversation": case_touch_conversation,
    "touch-conversation-4x3": case_touch_conversation,
    "touch-conversation-16x9": case_touch_conversation,
    "touch-conversation-20x9": case_touch_conversation,
    "conversation-skip": case_conversation_skip,
    "touch-cinematic": case_touch_cinematic,
    **{name: case_touch_briefing for name in BRIEFING_SHAPES},
    "stick-hitch": case_stick_hitch,
    "stick-travel": case_stick_travel,
    "pad-after-load": case_pad_after_load,
    "pad-team-heroes": case_pad_team_heroes,
    "pad-persisted": case_pad_persisted,
    "manual-continue": case_manual_continue,
    "combat-bench": case_combat_bench,
    "bug-report": case_bug_report,
    "pickup-models": case_pickup_models,
    "pickup-models-unloadable": case_pickup_models_unloadable,
    "script-lines": case_script_lines,
    "deadzone-render": case_deadzone_render,
    "ranger-render": case_ranger_render,
    "deadzone-water": case_deadzone_water,
    "extraction-free": case_extraction_free,
    "extraction-off": case_extraction_off,
    "extraction-paid": case_extraction_paid,
}

CASES.update({name: case_touch_cluster for name in CLUSTER_SHAPES})
CASES.update({
    "native-resolution": case_native_resolution,
    "lan-join-untouched": case_lan_join_untouched,
    "friend-by-code": case_friend_by_code,
    "friend-from-opensu": case_friend_from_opensu,
    "hero-skins": case_hero_skins,
})


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("case", nargs="?", choices=sorted(CASES))
    ap.add_argument("--port", type=int, default=DEFAULT_PORT)
    ap.add_argument("--binary", type=Path, default=BINARY,
                    help="which x2native build to run (A/B against an older "
                         "binary)")
    ap.add_argument("--set", action="append", default=[], metavar="KEY=VALUE",
                    dest="settings",
                    help="extra runtime cvar, repeatable (e.g. --set "
                         "jit.profile=65536). Passed to x2native as --set, "
                         "which outranks the conf file and the environment.")
    ap.add_argument("--boot-continue", action="store_true",
                    help="pad-persisted: boot through Continue first")
    ap.add_argument("--pacing", choices=("paced", "uncapped", "fast"),
                    default="fast",
                    help="fast = X2_UNPACED+unbounded scheduler; uncapped "
                         "= no guest frame cap only; paced = retail pacing")
    args = ap.parse_args()
    if not args.case:
        ap.print_help()
        return 2
    for setting in args.settings:
        if "=" not in setting:
            refuse("--set wants KEY=VALUE, got %r" % setting)
    if not args.binary.is_file():
        refuse("%s does not exist" % args.binary)
    options = RunOptions(binary=args.binary, pacing=args.pacing,
                         extra_settings=list(args.settings),
                         boot_continue=args.boot_continue)
    case = Case(args.case, args.port, options)
    try:
        CASES[args.case](case)
    except BaseException:
        case.shutdown()
        raise
    return case.finish()


if __name__ == "__main__":
    sys.exit(main())
