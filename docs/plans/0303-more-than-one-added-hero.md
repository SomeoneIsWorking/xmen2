---
id: 303
title: Room for more than one added hero
status: in-progress
created: 2026-12-31
---

Asked for on GitHub (issue 23): with mods only one hero could be added, every further one had to replace a hero of the
game.

## What it does

The first added hero still takes the place of the stand-in "default". Up to 20 more come behind the game's own 21.

- `src/native/more_heroes.cpp`: the game's character table (`external/xmen2-decomp/docs/notes/characters.md`) is made
  larger where it is allocated. Behind the game's part lie the names (the game's 297 are all in use), 20 records, a
  second pool of skills, the copies of what heroes start with, and two small tables that were as long as the list. The
  52 instructions with a name's address, and those of the small tables, are changed at the start; another executable
  than the original is refused there. Added heroes take no record from the enemies of a level.
- Their ids follow the last enemy's, so no id in a save or a script moves, and the game's own loops reach them.
- `data/herostat` is read once more behind the enemies' list, with the added heroes only (`derived_menus`).
- Saves (`saved_heroes`, `saved_added_heroes`): the game's part holds its own heroes only, as before. Behind its end
  every added hero follows by name, with a sum over the save before it, so what a longer save left in the buffer never
  counts. A hero whose mod is off stays in it. One who is not in it starts with the mod's values.
- Online the whole save block is sent, so a friend gets them too. Other mods are asked about before a join (plan 286).

## Seen, 2026-12-31, with Cable's mod and copies of it under other names

- An older save with 3 and with 21 added heroes: the game's heroes unchanged, the added ones with their own numbers at
  the common level. The team menu scrolls through all of them.
- Two in one team, a level change, experience, an autosave, and that save again: level, numbers and team as they were.
- That save with only the third hero's mod on, who then has the first place: his own values, the other two kept in the
  next save, and all three back with their mods. Without any mod: the game's heroes, the three kept.
- A save 0.5.43 made with Cable in the team.
- A new game with three: the starting team, the added ones at level 1 with their mods' values.
- A friend without the mods copies them and joins; both sides show the same team and levels.

## Left

- Not seen: mods of different heroes together, Windows, a phone.
