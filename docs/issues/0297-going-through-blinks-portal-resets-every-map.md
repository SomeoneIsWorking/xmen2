---
id: 297
title: Going back and forth through Blink's portal resets every map
status: resolved
symptom: after several trips through Blink's portal late in Act 3 all maps of every act are unexplored again and their enemies are back
state_items: []
tags: [saves, portal, maps]
created: 2026-12-30
updated: 2026-12-30
---

Reported on GitHub (issue 22, 2026-12-30) by a player on Windows, version not said. The player also runs a trainer, a
program that changes the game's memory. The worst of the three they reported: it takes away progress.

First step: read how the game keeps what each map remembers, how many maps it has room for, and what happens past that.

## Cause, read from the code on 2026-12-30

The original keeps what it remembers of a map, what was explored and what is left in it, for the five maps visited last
(`00466960`: five records of `0x55e0` bytes, the count at `+1ad64`; a sixth map takes the place of the one visited longest
ago). Trips through Blink's portal between acts visit more than five, so each older one starts anew. The port does the
same; that the trainer or something else also plays a part is not excluded.

Plan 0299 is to remember all of them. The records need another home than the save: its `0x2fc00` bytes hold five of them, 110 KB, and have
room for one more.

## Fix

The port keeps every record the game drops and puts it back when that map is entered again
([plan 0299](../plans/0299-the-game-remembers-every-map.md), `src/native/map_memory.cpp`).
