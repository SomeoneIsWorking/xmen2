---
id: 233
title: Play Online is not in the main menu once there is a save
status: open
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

The menu needs a seventh row, or an eighth with Join. Dropping Review instead would hide the
player's unlocked extras.
