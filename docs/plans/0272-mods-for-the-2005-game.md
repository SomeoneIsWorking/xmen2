---
id: 272
title: Mods made for the 2005 game
status: in-progress
created: 2026-12-29
---

Viewers on YouTube ask for mods made for the 2005 version: one that changes the exe (a Brotherhood roster) and ones that
add or replace characters. The user wants mods supported and easy to install (2026-12-29), and players told once a
release has it.

## What a player does

Options > Mods > Add a Mod, choose the downloaded ZIP or 7z, start or load a game. No restart (user's rule,
2026-12-29). Each mod is a row, on or off; those
that are off can be removed. The install is never written.

## How it works

- `src/mods/mod_library`: each mod is a folder under the port's own `mods/`, its files named by their place in the
  install. An archive put into `mods/` by hand is taken in at the next start, for systems without a file window.
- `mod_layout`: the game's folders nearest to the top of the archive count, in any letters; deeper ones (bonuses, other
  looks) do not. Refused in words: a changed `XMen2.exe` (issue 271), RAR, several versions of the same files, none of the
  game's folders.
- `mod_session`: what is on is served in front of the install by `derived_menus`. A change counts from the
  next game that is started or loaded, or, when no hero comes or goes, the next level. The game fills its list of
  heroes once a run, so its reset has it emptied and filled again by its own functions. An English file counts
  for the other languages when they have none. After two starts in a row that did not reach the menu or a level, a start
  goes without mods and the page says so.
- `hero_entries`: a hero's text for the list of heroes, which mods ship to be pasted by hand, is put into
  `data/herostat` and the portrait packages by the port. The list holds 21 and saves go by a hero's place in it, so a new
  hero takes the place of the stand-in "defaultman", which nobody plays: one added hero at a time, and nobody leaves.
- `mod_heroes_override`: an added hero is always there to choose; the save holds nothing of it.
- `saved_team`: a save names its team. When a hero in it is in no list any more, the first unlocked hero outside the
  team takes the place; the game would play the missing one unseen. The save itself stays as it is until the next one.
- Loading from the pause menu resets nothing. When a mod was changed, the port has the game reset itself before the save
  is read, and hands the party to its player again after the level is up.

## Tried by hand, 2026-12-29: Cable by Enigma and hemlot, v3.9

In a copy of the install, before the page existed: portrait, team menu, his page and skills, the hero wheel, his Plasma
Rifle, in a save made without the mod (it needed issue 284's fix).

## Seen in the product, 2026-12-30, with that mod's download

Added through the page while a level runs; after Continue he is in the hero list with his portrait, joins, fights enemies
that were put in, and is saved. That save opened without the mod has Colossus in his place. Loading that save from the
pause menu with the mod just added, turned off and turned on again. Turning off and removing.

## Left

- Not seen: his later powers, voice and costumes; the system's file window from the page; a phone.
- A second added hero: somebody has to step aside, the player's choice.
- Costume packs that are loose files without the game's folders.
- A friend online without the same mods: the page asks for the same ones, nothing checks it (plan 286).
