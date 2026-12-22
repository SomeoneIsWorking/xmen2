---
id: 227
title: The power ring covered the potions on touch
status: resolved
symptom: While a power button is held the game draws its own ring of powers at the top left, over the potions
state_items: S020
tags: touch,hud
created: 2026-12-22
updated: 2026-12-22
---

# 0227 — The power ring covered the potions on touch

Seen by the user on their Honor phone (v0.5.0, 2026-12-22). A held power button is RT to the game, and RT raises
the retail ring of the hero's four powers (`FUN_005a6c60` fills it, `FUN_005a70a0` draws it while the byte at
`+0x18` is set). The touch HUD keeps the potions in that corner, and its power buttons already show the same
four powers.

Fixed in `src/native/power_slots_runtime.cpp`: while touch is the input the ring stays hidden. With a pad or
the keyboard it is unchanged.
