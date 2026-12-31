---
id: 312
title: Many hero mods together do not fit the list, and in one folder some heroes come without their files
status: investigating
symptom: "Only 12 mods can be added; several unpacked into one folder give heroes without pictures, and choosing one crashes"
state_items: []
tags: [mods, options]
created: 2026-12-31
updated: 2026-12-31
---

Reported on GitHub (issue 23, 0.5.44): the list takes 12 mods, fewer than the 21 heroes there is room for. A set of PSP
heroes unpacked into one folder works; a set of heroes from Marvel: Ultimate Alliance in one folder does not: many have
no pictures and choosing them ends the game. Each of them works alone.

## Cause

- The 12: the Options menu holds 175 items (`external/xmen2-decomp/docs/notes/menus.md`) and used about 150, so there
  were only so many rows for mods.
- `lay_out_mod` took the files of the game folders nearest to the top of what was added and left deeper ones out, which
  is right for one mod with extras. The heroes came from every text at any depth. In a folder of mods packed
  differently, those one folder deeper gave a hero and none of the hero's files. Not seen with the reporter's mods; it
  is what the code did, and it fits what was described.

## Fix

- `src/input/list_window.hpp`: the 12 rows stand for the mods on screen, so the page takes 64 of them, as many as can be
  shared online.
- `lay_out_mods`: in what is added, folders that bring different heroes are mods of their own, each laid out by itself.
  Another version of a hero who is in already stays out.
- `heroes_with_files`: a hero whose model or animations neither the mods nor the install has is left out, and the Mods
  page names the hero and the file. A costume without a model is not offered.
- Where two mods have the same file, the later one's counts, and the log says how many.

## Seen, 2026-12-31

In the game with 22 mods: the page scrolls through all of them, and the one whose model is missing is named under the list
and not in the game. A folder of mods packed at different depths: in `tests/test_mod_library.cpp` only.

## Left

- Whether it is what the reporter's mods needed. Also what a missing powerstyle, talent file or portrait does.
