---
id: 265
title: The Android game is set up from the computer, game files included
status: planned
created: 2026-12-25
---

# 0265: set up on Android from the computer

Asked for on 2026-12-25 for every port: an agent puts the game on a phone or tablet with its files, and nobody touches
the screen. The shared side is android-port 22000f2 (`docs/remote-setup.md`): the computer leaves the files in the
app's own folder, the app checks them with its set-up rules and takes them.

- The game and saves stay in the folder the player chose (Documents/X-Men Legends 2), reached through Android's file
  picker permission. The handed files lie outside it, so taking them there would be a copy.
- To decide: read a handed game where it lies, or move it into the chosen folder without storing it twice.
- `HandedFiles::take` has not run on a device; try it on the tablet with the whole game folder.
- On the phone, starting the game needs the user's yes.
