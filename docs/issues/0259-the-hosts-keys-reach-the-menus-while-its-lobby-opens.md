---
id: 259
title: the host's own key presses reach the menus while the port opens its LAN lobby
status: resolved
symptom: "a friend joins while the host plays on; the host's game starts a new campaign, or the lobby takes a minute longer to open, and both land in the tutorial"
state_items: S023
tags: lan,multiplayer,input,menus
created: 2026-12-25
updated: 2026-12-25
---

# 0259 — the host's own key presses reach the menus while the port opens its LAN lobby

Seen on 2026-12-25 with this PC hosting and the Ally joining. To let a player in, the port leaves the
level and walks the retail menus with presses of its own. The player's presses arrived too: a Return
moved the main menu into New Game, the intro and the tutorial replaced the running campaign, and the
script failed after 60 s. The retry then hosted the new campaign, so both machines loaded the tutorial.

`x2::input::menus_driven` (`src/input/driven_menus.hpp`) is set while the director walks the menus.
`dinput_device_get_state` then gives the game neutral devices and only the director's keys, and the
event loop drops new clicks, touches and pointer moves. Once the lobby waits for players, input is the
player's again. `tools/live_case.py lan-join-untouched` keeps pressing keys on the host throughout.
On 2026-12-25 the build without it lost its first attempt to New Game in that case; the build with it opened the lobby at
once and both games loaded the host's map.
