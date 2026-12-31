---
id: 303
title: Room for more than one added hero
status: planned
created: 2026-12-31
---

Asked for on GitHub (issue 23): with mods only one hero can be added, every further one has to replace a hero of the
game. Comes after 0.5.42.

## What sets the limit

Not the select screen: its list scrolls through whatever the list of heroes holds. It is the game's code and its save
(character table, `0x0044b8f0`; read from the code, 2026-12-31):

- Names: room for 297, enough. An entry's place is also its unlock number.
- Character records: 31 for the 21 heroes and the enemies of the level together (`0x0044c030` stops at `0x1f`). Every
  added hero takes one from the enemies.
- Hero skill blocks: two sets of 22 with `0x160` bytes each (`0x0044a2a0`, `0x0044ae90`); the 21 heroes use 21.
- The save: heroes one after another in the order of the list, without a name or a count, then unlock numbers, then 22
  blocks of fixed size (`0x0044b970`). One hero more moves all that follows.
- Tables of 21 by a hero's place: `0x00a6a800`, `0x006d8850`, `0x006d87a0`, `0x006d87f8`, and the `< 0x15` in the skin
  names at `0x004c2460` and `0x004c2a30`. What each is for is not looked into yet.

Tried on 2026-12-31 with copies of a mod's hero behind the 21: one more crashes while an older save is loaded, five more
while the list is filled.

## What it takes

- Larger tables for records and skill blocks, owned by the port, behind the game's own functions that hand them out.
- The save keeps the game's layout for the 21 places, so older saves load and the original game reads new ones. Added
  heroes go into a part of the port's own, by name, never by place; one whose mod is off stays in it untouched.
- Unlock numbers of the enemies' names behind the heroes must not move, as saves and scripts hold them.
- Online: everybody has the same list in the same order. The comparison of mods before a join (plan 286) covers it; a
  copy without the larger tables is another version and is refused as one.

First step: the uses of the tables of 21, and a new game with two added heroes in one team.
