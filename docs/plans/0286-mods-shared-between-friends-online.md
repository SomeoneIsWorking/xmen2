---
id: 286
title: Mods shared between friends online
status: planned
created: 2026-12-30
---

Asked for on 2026-12-30: players online can download each other's mods, if they trust the other player. It comes after
plan 272, whose folder per mod and list of what is in play it builds on, and closes that plan's gap of nothing checking
that friends play with the same mods.

## What a player sees

- Joining a friend whose mods differ names what differs before the game starts: mods to download, and own mods that the
  friend plays without.
- Missing ones are offered with their name, size and whose they are, and the question whether that player is trusted.
  Nothing is sent or taken without a yes. No means joining is given up, as the two games would differ.
- A download shows its progress and can be stopped. The mods it brings count from the game that is then joined; they stay
  on the Mods page afterwards, marked with the player they came from.
- A mod's owner can keep it from being offered.

## What it needs

- A digest per mod over its files' places and content, exchanged when friends connect, before the lobby.
- The files over the friends' own connection, in pieces with a digest each, taken up again after a break.
- What arrives is a stranger's file: into a folder beside the library, with limits on size, number and unpacked size,
  through the same `mod_layout` as an archive from the disk, so only the game's own kinds of files and never a program.
  It joins the library only complete and with the promised digest.
- The game's own readers of those files are from 2005 and trust them, so the question about trust stays even with every
  check above.
- For the time of the game the friend's set is played; the player's own on and off choices come back afterwards.
