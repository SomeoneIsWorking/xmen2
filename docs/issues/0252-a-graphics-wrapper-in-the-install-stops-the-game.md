---
id: 252
title: A graphics wrapper's DLL in the game folder stops the game
status: resolved
symptom: After the splash a box says D3D8.dll is missing or could not be loaded; the game crashes, also after Ignore
state_items:
tags: install,loader
created: 2026-12-24
updated: 2026-12-24
---

# 0252: a graphics wrapper's DLL in the game folder stops the game

Reported through Quiver on 2026-12-24 with v0.5.5 on Windows 11. Every version up to v0.5.12 does it, on every system.

## Cause

- libIGCore loads every `.dll` its sweep of the install lists (C148) and shows its report box for each one that
  LoadLibraryA refuses. A wrapper for the original game, such as dgVoodoo or a Direct3D 8 to 9 converter, puts a
  `D3D8.dll` beside `XMen2.exe`. No such file can run in the port, which draws the game itself.
- Ignore then crashed. The engine asks FormatMessageA to allocate the message (`FORMAT_MESSAGE_ALLOCATE_BUFFER`) and
  frees it with LocalFree; the port wrote the text over the caller's pointer, so the free stopped the run.

The port's own package never asks for `d3d8.dll`: it imports only libraries every Windows 10 and 11 has. Wine did not
hide anything; no test install had such a file.

## Fix

- The game's directory listings leave out a `.dll` that LoadLibraryA would refuse (`kernel32_find.cpp`), and the log
  names each one once.
- FormatMessageA allocates when asked to, and a refused LoadLibraryA sets ERROR_MOD_NOT_FOUND.

`tools/live_case.py foreign-libraries` starts the game from an install with a `D3D8.dll` and a `ddraw.dll` in it.
