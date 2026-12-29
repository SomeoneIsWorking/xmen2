---
id: 272
title: Mods made for the 2005 game
status: planned
created: 2026-12-29
---

Viewers on YouTube ask for mods made for the 2005 version: one that changes the exe (a Brotherhood roster) and ones that
add or replace characters. The user wants them supported later (2026-12-29). Nothing is scheduled.

To find out first: which of them only replace files, which the port can already read from the install, and what the exe
ones change. A changed exe also meets issue 271.

## Tried, 2026-12-29: Cable by Enigma and hemlot, v3.9

It only brings files: copied into a copy of the install, whatever the letters' case, plus three lists edited by hand as its
readme says (`Data/herostat`, `Data/review_paths`, `Packages/generated/maps/package/menus/characters_heads*`). It works since
issue 0284: portrait, team menu, his page and skills, the hero wheel, walking, fighting and his Plasma Rifle, in a save
made without the mod. Not tried: his later powers, his voice, his other costumes.

- The table holds 21 heroes and the game fills it, so he took Toad's place.
- A new hero has to be unlocked; the test did it with `runscript unlockCharacter('Cable','')`.

What a player would need from the port: choosing a mod's archive, the lists merged for them, and room for more than 21.
