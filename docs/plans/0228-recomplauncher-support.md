---
id: 228
title: the port is listed on RecompLauncher and fits it
status: in-progress
state_items: [S017, S022]
created: 2026-12-22
---

# 0228: RecompLauncher support

## The request (2026-12-22)

X-Men Legends II is to be listed on RecompLauncher, and the port made to fit the launcher. The
website entry is handled outside this repository.

## Design

- `recomplauncher.json` is the one source; `tools/launcher_manifest.py` stages it into
  the AppDir root and the Windows folder, and the release workflow puts it beside the `.app`.
  It asks for the folder of the player's PC installation, checked by `XMen2.exe`, and passes it as
  the port's one positional argument.
- A folder given that way to a packaged build must hold `XMen2.exe` itself; it is validated and
  published as the installation, without being remembered. A refusal exits with 3, which the file explains.
- `RECOMPLAUNCHER_DATA` moves the whole user-data directory: saves, settings, logs, bug reports,
  recordings and the friends identity (`config_directory_use`).
- A launcher folder with no saves starts from a copy of the player's own (`save_adoption`): whole or
  not at all, never over a save, the originals only read.
- The launcher edits `x2native.conf`. The `launcher_manifest` test gives every value it can write
  to the port's settings parser. A first start is borderless, so Big Picture gets a full screen.
- Its `dumps` list is the one table of accepted game files (CRC32): the build puts it on the desktop
  and Android setup screens, and the `launcher_manifest` test holds the README to it. The port does
  not refuse other copies, whose files it has not seen.
- The port has no updater, so `RECOMPLAUNCHER=1` changes nothing.

## Progress

- [x] File, data folder, installation argument and packaging.
- [x] The player's existing saves are there on the first start.
- [ ] A release that carries it, installed and played through the launcher.
