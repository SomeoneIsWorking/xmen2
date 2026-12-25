---
id: 265
title: The Android game is set up from the computer, game files included
status: done
created: 2026-12-25
---

# 0265: set up on Android from the computer

Asked for on 2026-12-25 for every port: an agent puts the game on a phone or tablet with its files, and nobody touches
the screen. The shared side is android-port 22000f2 (`docs/remote-setup.md`).

- The computer hands over `game`, the folder with `XMen2.exe` directly in it, and `saves` when there are any.
- `handed_game` (`src/native/handed_game.cpp`) checks the game with the set-up screen's rules, moves it to `game/` in
  the app's own folder and plays it there, so it is stored once. `saves/` lies beside it; saves already there stay.
- A folder the player chose comes first: with a game in it, handed files are left alone.
- A refused game stays where it is, and the set-up screen and `handed.refused` say why.
- Android asks about notifications only when the player is about to import a ZIP.
- The debug build is an application of its own (`.debug`), so it goes beside the released one.

Seen on the Huawei tablet on 2026-12-25 with a fresh test install: another build of the game refused by name, the
whole game (2.2 GB) copied in 50 seconds and at the main menu with no tap, and started again.

What is set up this way goes with the app when it is uninstalled: Android gives the app no folder of the player's
without a choice on the screen.
