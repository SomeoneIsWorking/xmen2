---
id: 262
title: Setup accepts another build of the game, and on Android never says why it refuses one
status: resolved
symptom: Several ZIPs tried and none works, with no reason given; a different XMen2.exe passes setup and the game then crashes
state_items:
tags: install,android,setup
created: 2026-12-25
updated: 2026-12-25
---

# 0262: setup does not say why an install is refused

A YouTube viewer tried several ZIPs on 2026-12-25 and none worked; they also asked for Spanish.

## Cause

- The Android screen dropped the reason native code gave and always said the install is not usable.
- Setup only checked that `XMen2.exe` is an x86 program. The port replaces functions at fixed addresses, so another
  build passed setup and could not run.

## Fix

- `game_build_refusal` (`src/native/game_build.cpp`) compares 16 pages spread over the game's code. Half of them must
  match, so a copy with a few patched bytes is still accepted, while another build is refused with its own CRC32 and
  the accepted one. A whole-file CRC32 would refuse patched copies that run today.
- The Android screen shows the reason native code gives.
- A ZIP that cannot be used is told what it must hold.

## Not known

Whether a Spanish PC release has the same `XMen2.exe`. The English one allows Spanish text in `build.ini`, but its
files hold Spanish only for the settings labels (`igctspa.bnx`).
