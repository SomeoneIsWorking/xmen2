---
id: 286
title: Mods shared between friends online
status: done
created: 2026-12-30
---

Asked for on 2026-12-30: players online can download each other's mods, if they trust the other player. It comes after
plan 272, whose folder per mod and list of what is in play it builds on, and closes that plan's gap of nothing checking
that friends play with the same mods.

## What a player sees

- Joining a friend whose mods differ names the ones to download before the game starts. Own mods that the friend plays
  without only stay out of that game.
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

## How it is built

- `src/net/mod_share` (UDP 5167, own thread) tells what is in play and gives files, each asked for by its sha256; a piece
  window keeps the pace on a slow or lossy way, and what is already here is not fetched again.
- `src/mods/mod_manifest` reads the friend's lists with limits; `ModLibrary::take` puts a complete mod in place, off in
  the player's own games, with the friend's name.
- `src/native/friend_mods` takes the steps before a join: the question (its "Do not join" is lit), the row "Stop Copying
  40%", the reason when a game is not joined.
- Only the 2005 game's data formats are taken, never a program or a script, so a mod with files in `scripts/` is not
  given; places are plain names inside the mod's folder; all mods of one game together hold at most 2 GB and 20,000
  files. Before a yes only the list of names is fetched, 16 KB at most.
- Mods > Share with Friends keeps all of them from being offered.

Seen with two copies on this PC, connected by code, with Cable's mod only on the host: the question, no, stop and take up
again, the copy, Cable in the party on both sides, the own mods back after leaving, and a host who does not share.

Not seen: two real machines over the internet, a phone, the player's name on the Mods page.
