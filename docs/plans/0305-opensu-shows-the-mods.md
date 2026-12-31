---
id: 305
title: openSU lists the game's mods
status: in-progress
created: 2026-12-31
---

openSU can install, turn and remove a port's mods when the port describes them (its issue 646, `sdk/port`).

- `opensu_link` writes the description, `opensu-mods.json`, into the config folder at each start: mods are ZIP and 7z
  files the port unpacks itself, in `mods` beside the saves. With another save folder than the usual one it writes none.
- A mod goes by its archive's file name, or by its folder where there is no archive. So openSU finds the folder, an
  archive put into the folder is unpacked under its own name, unchanged (`ModLibrary::name_of`).
- While the game runs openSU touches only the archive and then asks for the mods (`mods_in_folder`): a new or changed one
  is unpacked beside the game, one that cannot be used is named with the reason, and the folder of one that is gone is
  deleted at the next start, since the game may still open its files.
- A change counts from the next game started or loaded, as on the Mods page. The order of mods is by name, and no site is
  named: none was looked at.

Seen on 2026-12-31 over the socket in the hidden game: put in, turned off, replaced by a newer one (it stays off), a
damaged one, taken away.

## Left

- `X-OpenSU-Mods` in the menu entry. An entry in an AppImage cannot name a player's folder; openSU was asked to take `~/`.
- openSU itself beside the game was not looked at.
