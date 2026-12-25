---
id: 221
title: A kill wave at 7 to 10 fps crashes in libIGCore
status: resolved
symptom: With the process slowed to 7-10 fps, killing waves of enemies in Dead Zone ends in a SIGSEGV at address 0x19c
state_items: S003
tags: crash,gameplay
created: 2026-12-22
updated: 2026-12-25
---

# 0221 — A kill wave at 7 to 10 fps crashes in libIGCore

The frame rate had no part in it. The game keeps at most 120 parsed scripts per level
(`external/xmen2-decomp/docs/notes/console.md`) and faults on the 121st at `0x19c`. The runs sent one
new script file through `/script` for every spawn and every kill, so the waves filled that cache.

`/script` now reuses the file of a text it has already sent and answers 409 when the cache is full.
The live cases send a wave as one script. Eight waves at 8 fps run through. A crash report now also
lists the return addresses on the guest stack, which is what names the game's own callers.
