---
id: 292
title: Touches miss the game's menus on a screen with display scaling
status: resolved
symptom: On a touchscreen whose display scaling is above 100 % a tap in the game's own menus lands away from the finger
state_items: [S006]
tags: [touch, input]
created: 2026-12-30
updated: 2026-12-30
---

Found while trying the automap's zoom on a desktop at 250 %; no player has reported it.

Cause: a contact is kept in pixels, and `win32_pointer_touch_client` mapped it by the window's size in window units, which
is smaller by the scaling. Phones have no such scaling.

Fix: the contact is divided by the window's pixel density first.
