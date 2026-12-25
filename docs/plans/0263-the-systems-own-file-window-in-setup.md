---
id: 263
title: Setup opens the system's own file window through setup-ui
status: in-progress
created: 2026-12-25
---

# 0263: the system's own file window in setup

Asked for on 2026-12-25 for every port, also when a controller is used. It ships with the next release, not one of its
own.

- Setup uses `setup_ui::SystemDialog` in place of its own SDL file window code. The screen keeps drawing while the
  window is open.
- A system without such a window says so on the setup screen, and asks for the files to be dragged onto it.
- `tools/appimage_setup_probe.py` runs both cases with a hidden display and a stand-in for the system's window.
- Android keeps its own folder and ZIP pickers.

## Left

- A chooser that works with only a controller where the system has no file window (a console-like session), where
  nothing can be dragged. zelda3d-revamped has one (`app/src/folder_browser.cpp`); it belongs in setup-ui.
- The real window has not been looked at on Windows, macOS or a Linux desktop portal.
