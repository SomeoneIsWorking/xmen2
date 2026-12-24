---
id: 248
title: The team menu has no pad button for the previous hero
status: resolved
symptom: on a hero's details RT goes to the next hero and LT does nothing; the keyboard has a key for both
state_items: []
tags: input,pad,menu
created: 2026-12-24
updated: 2026-12-24
---

Reported on GitHub (issue 14) for v0.5.0.

Retail binds the menus' "previous" action to the C key only (decomp `docs/notes/menus.md`, "The team menu").
`src/native/team_hero_back.cpp` posts it for LT on the stats, gear and AI tabs. On the skills tab LT keeps its retail use,
the skill's Details.

The reporter then asked for the consoles' LB and RB, since LT does something else on the skills tab. LB is free in the menus
and now carries the game's "previous" action in all of them (`pad_menu_layout` in `src/input/pad_binding_rows.cpp`), so it
turns to the previous hero on every tab. RB stays what the PC game made it, Assign on the skills tab and Drop on the gear tab,
so RT remains the next hero. `tools/live_case.py pad-team-heroes` turns both ways, on the skills tab too.
