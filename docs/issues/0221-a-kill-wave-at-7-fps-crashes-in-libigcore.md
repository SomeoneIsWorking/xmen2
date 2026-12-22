---
id: 221
title: A kill wave at 7 to 10 fps crashes in libIGCore
status: open
symptom: With the process slowed to 7-10 fps, killing waves of enemies in Dead Zone ends in a SIGSEGV at address 0x19c
state_items: S003
tags: crash,gameplay
created: 2026-12-22
updated: 2026-12-22
---

# 0221 — A kill wave at 7 to 10 fps crashes in libIGCore

Both runs that spawned and killed waves of six enemies in `act1/deadzone/deadzone2` while the process
was stopped and continued to hold it at 7-10 fps crashed: SIGSEGV at guest address `0x19c`, the
engine last in block `0x20b15388` (libIGCore.dll, `0x10075388` at its preferred base), under the
frames `0x0055beb0`, `0x00401d70`, `0x006725f4`. The same waves at about 95 fps do not crash.

Found while reproducing [issue 202](0202-a-dropped-item-can-be-usable-and-undrawn.md); not yet traced.
