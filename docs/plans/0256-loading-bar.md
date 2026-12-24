---
id: 256
title: A loading bar
status: done
created: 2026-12-24
---

# 0256: a loading bar

Asked for by the user: a start with Continue on the phone was a minute of black that looked like a hang (issue 229). When the
game is loading it should say so, with a bar, so it is clear it is not stuck.

- A load holds the game's thread, so nothing was drawn during one. `src/native/load_screen.cpp` counts the files the game
  opens and, at most ten times a second between two of them, presents the last picture again with "Loading" and a bar over it
  (`src/ui/loading_document.cpp`, `gpu_frame_repeat`).
- A start with Continue opens the game's own loading screen for its level, as the user remembered it: the port refused that
  command, a rule meant for a start to the main menu (`src/native/startup.cpp`). The start is the legal text, a moment of
  black, then the level's picture.
- It shows from the start's first picture to the level, and for every level load, once a load has taken a second.
- How far a load is, is the files opened out of the usual number: 1,390 for a start with Continue, 400 for the Sanctuary. Near
  the usual number the bar slows down instead of filling early (`src/presentation/load_progress.cpp`).
- Not in the browser, where a page shows nothing until the game's thread yields.
- Each load leaves a line in the log with its files and seconds.

`load_progress` checks the bar; `tools/live_case.py loading-bar` watches a start and a level load with each file opened 8 ms
slower (`--set loading.slow_us=8000`).
