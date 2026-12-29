---
id: 277
title: Options and the first X-Men menu open with a stall
status: resolved
symptom: The picture stands still for about half a second when Options opens from the menu
state_items: [S008]
tags: performance,menus,loading
created: 2026-12-29
updated: 2026-12-29
---

# 0277: opening Options stalls

Reported by the user on 2026-12-29: the menus should answer at once; menu to Options waits too long.

A hidden run on this PC shows one frame of 543 ms as Options opens and one of 494 ms as the X-Men menu opens for the
first time (172 ms the second time).

## Cause

Opening a menu stops all sounds through the game's fade-out (`FUN_0058fc70`), which stands in a loop for 0.16 s
(`FUN_0058fdf0`) after each step so that the lowered volume is heard before the sounds stop. Options does this twice,
and little else happens in that frame: `tools/live_case.py menu-open` samples it.

## Fix

The mixer mixes the next 0.16 s of what is playing ahead, falling to silence, and plays that on its own; the game stops
its sounds at once (`src/native/sound_fade.cpp`, `dsound_mixer_fade_out`). Three openings of each menu, before and after:
X-Men menu 166 to 175 ms, Options 425 to 472 ms; now no frame long enough to be reported. The same wait stood in every
movie change and level load.

Not judged by ear yet.
