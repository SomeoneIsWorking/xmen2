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

## Left

- The real window has not been looked at on Windows, macOS or a Linux desktop portal.
