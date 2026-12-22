---
id: 233
title: Play Online is not in the main menu once there is a save
status: resolved
symptom: a player with a save has no way to Your code and Join by code
state_items: [S023, S026]
tags: lan,multiplayer,main-menu,friends
created: 2026-12-22
updated: 2026-12-22
---

# 0233: no way to the friend codes with a save

The main menu has six rows. With a save, Continue is added and Play Online leaves
(`continue_policy.cpp`), a choice made when the online menu led nowhere. Your code and Join by code
are in the lobby behind it, so a player with a save cannot reach them.

The derived main menu now has a seventh row after the sixth (`main_menu_row.cpp`), drawn as a card
of the game's own art, since the menu's scene has no place for it. With a save the rows are
Continue, the five others and Play Online. With a LAN game to join as well, Review makes room.
Checked live: by keys through the whole chain, and by touch, Play Online opens the online menu with
a save, and the retail six rows are unchanged without one.
