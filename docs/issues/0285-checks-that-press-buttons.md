---
id: 285
title: Live cases that only walked menus
status: resolved
symptom: many of tools/live_cases_*.py stepped through menus with presses and waits, which broke with every menu change and showed no fault a player would notice
state_items: [S008]
tags: [tests, control-channel]
created: 2026-12-30
updated: 2026-12-30
---

The rule (2026-12-30): input that can reach other programs (uinput, events sent to the desktop) is banned. Input inside
the product stays: the control channel's `/key`, `/pad` and `/touch`, the replays of bug reports, and the port's
`X2_VIRTUAL_PAD`, which is SDL's in-process joystick and which no other program sees. No test only walks menus.

Deleted: the live cases that only walked menus and `tools/live_visible.py`, which clicked on the desktop's display with
xdotool. `tools/run_shim.py` sends its keys to the game under Wine on a hidden display of its own, so it stays.

An agent that needs to see a menu plays it live through the control channel; `/console`, `/menu/action`,
`/options?choose=` and `/mods?add=` call the game's own functions.
