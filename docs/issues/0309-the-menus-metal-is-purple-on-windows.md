---
id: 309
title: The menus' metal is purple on Windows
status: resolved
symptom: grey steel in the menus and on the hero wheel shows purple, pink, green or cyan blocks, on Windows only
state_items: [S003]
tags: [rendering, textures, hud, menus, windows]
created: 2026-12-31
updated: 2026-12-31
---

Reported on GitHub (issue 20, 2026-12-31) with a picture; the hero wheel of issue 0287 is the same metal. Linux is clean.

## Cause

The game makes the smaller sizes of these pictures itself, with Direct3D's own compressor, which holds six values on the
x87 stack at once. The x86-64 translator keeps the game's x87 values in the CPU's own x87 registers and took them to be
empty whenever a call out of the game came back. A graphics driver or an overlay that leaves values there takes room the
compressor needs, and its colours come out wrong. Three values left on purpose give teal and dark red blocks in grey.
That a driver does so on the player's PC is an inference: nothing else fits a fault of Windows players only.

## Fix

- x86port empties the CPU's x87 registers of what host code left, before translated code goes on
  (`x86p_jit_engine_set_host_left`), and the log names the call that left it.
- The port compresses these pictures itself (`block_compressor.cpp`), with the same bytes as the original, checked on
  blocks the original compressed.
