---
id: 304
title: An added hero has 1 in every number in a save made without the mod
status: resolved
symptom: after adding a hero mod the hero shows up, but strength, speed, body and mind are all 1
state_items: [S033]
tags: [mods, heroes, saves, stats]
created: 2026-12-31
updated: 2026-12-31
---

Reported on GitHub (issue 23); the player's mod, version and save are not known.

A save tells the heroes by their place in the list, not by name. An added hero takes the place of the stand-in
`default`, so a save made without the mod filled him with what the stand-in had: 1 in each number, level 1 beside a team
at 7, no starting skills, and four buttons with powers no hero has. Seen with Cable, whose mod gives 16, 16, 16 and 20.

Fixed in `src/native/added_hero_override.cpp` with the rules in `src/mods/added_hero`: after a save is read, a hero with
the stand-in's numbers gets the mod's own, which the game keeps from filling its list, and at least the experience
every hero outside the team has. In a save that was played on with such a hero, the points given since stay on top.

Read from the running game with Cable: in an older save, and in one played with him before, he has the mod's numbers,
level 3 as the others outside the team, and his own powers on the buttons.

In place of an existing hero (Cable's entry under Storm's name) nothing is wrong: a new game starts from the mod's
numbers, an older save keeps what that hero had reached, as in the original game.
