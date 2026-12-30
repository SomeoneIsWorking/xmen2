---
id: 263
title: Setup opens the system's own file window through setup-ui
status: in-progress
created: 2026-12-25
---

# 0263: the system's own file window in setup

Asked for on 2026-12-25 for every port, also when a controller is used. It ships with the next release, not one of its
own.

- Setup asks through setup-ui's `View::choose` in place of its own SDL file window code. The screen keeps drawing
  while the window is open.
- A system without such a window gets a list of folders and files on the setup screen, which a controller alone works.
- `tools/appimage_setup_probe.py` runs both cases with a hidden display and a stand-in for the system's window.
- Android keeps its own folder and ZIP pickers.

## Shown

- macOS, 0.5.32, 2026-12-30, hidden, with a stand-in answering for the system's window: the file and the folder button
  each ask for the right thing (macOS has no one window for both), cancelling returns to setup, a path with spaces
  arrives whole, and a folder, a ZIP and `XMen2.exe` are each accepted and remembered. An empty folder and one without
  the game's content are refused with the reason, and the next window opens at the last place.

## Left

- The real window has not been looked at on Windows, macOS or a Linux desktop portal, nor whether it opens in front.
- On macOS its title is only "Open", and every file can be picked: SDL drops the file types because the list holds an
  "All files" entry. Wrong files are refused afterwards.
