---
id: 312
title: Many hero mods together do not fit the list, and in one folder some heroes come without their files
status: resolved
symptom: "Only 12 mods can be added; several unpacked into one folder give heroes without pictures, and choosing one crashes"
state_items: []
tags: [mods, options]
created: 2026-12-31
updated: 2027-01-01
---

Reported on GitHub (issue 23, 0.5.44): the list takes 12 mods, fewer than the 21 heroes there is room for. A set of PSP
heroes unpacked into one folder works; a set of heroes from Marvel: Ultimate Alliance in one folder does not: many have
no pictures and choosing them ends the game. Each of them works alone.

## Cause

- The 12: the Options menu holds 175 items (`external/xmen2-decomp/docs/notes/menus.md`) and used about 150, so there
  were only so many rows for mods.
- `lay_out_mod` took the files of the game folders nearest to the top of what was added and left deeper ones out, which
  is right for one mod with extras. The heroes came from every text at any depth. In a folder of mods packed
  differently, those one folder deeper gave a hero and none of the hero's files.
- Where all lie equally deep, the folder was refused instead ("several versions of the same files"), as those mods share
  textures.
- A mod's folder put into the port's `mods` folder by hand was listed as on, and nothing of it was in the game.

## Fix

- `src/input/list_window.hpp`: the 12 rows stand for the mods on screen, so the page takes 64 of them, as many as can be
  shared online.
- `lay_out_mods`: in what is added, folders that bring different heroes are mods of their own, each laid out by itself.
  Another version of a hero who is in already stays out.
- `heroes_with_files`: a hero whose model or animations neither the mods nor the install has is left out, and the Mods
  page names the hero and the file. A costume without a model is not offered.
- Where two mods have the same file, the later one's counts, and the log says how many.
- `ModLibrary::take_in_place`: a mod's folder put into `mods` by hand is taken in at the next start. The author's other
  files stay in it, and a folder that is no mod is not listed.
- `install_handlers` ignores SIGPIPE: while many mods were unpacked, a control client that gave up waiting ended the game.

## Seen, 2027-01-01

With the reporter's mods, all by Enigma: 16 from Marvel: Ultimate Alliance (Arachne, Captain America, Captain Mar-Vell,
Daredevil, Doctor Doom, Hulk, Human Torch, Invisible Woman, Luke Cage, Mister Fantastic, Ms. Marvel, Silver Surfer,
Spider-Man, Spider-Woman, The Thing, Thor) and 4 from the PSP game (Cable, Cannonball, Dark Phoenix, X-Man).

- 0.5.44, the 16 in one archive, 14 of them one folder deeper: only Hulk and Silver Surfer have a picture, and picking
  Spider-Woman ends the game. That is what was reported.
- 0.5.46, the same archive: all 16 have their picture, each was picked and played in a level.
- 0.5.47, the 16 as separate 7z files and the 4 as unpacked folders: all 20 have their picture, each was picked and
  played in a level.
