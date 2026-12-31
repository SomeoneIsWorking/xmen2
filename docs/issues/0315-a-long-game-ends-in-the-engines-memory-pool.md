---
id: 315
title: After many level loads and hero changes the game ends in the engine's memory pool
status: resolved
symptom: "crash SIGSEGV in libIGCore 0x1006a500 (block 0x20b0a500) right after VirtualQuery, address at the start of a page"
state_items: []
tags: [memory, kernel32, crash, mods]
created: 2027-01-01
updated: 2027-01-01
---

Seen in the hidden game with 20 hero mods, while the fourth team of four was put together, 8 minutes in.

## Cause

The pool walks a range with `VirtualQuery` and commits only what is reported as reserved. The port kept the pages given
back with `VirtualFree(MEM_DECOMMIT)` in a table of 256 entries. An entry left it only when a later commit covered it
whole, so overlapping ones piled up. Once it was full, a page given back was reported as committed, and its next use
ended the game. Any long game could get there; many large mods only got there sooner. The table of reservations had the
same limit, and a reservation refused for the memory budget stayed in it.

## Fix

- `VirtualQuery` asks the page table of `guest_memory.cpp` (`guest_memory_access_run`), which also decides whether an
  access faults, so the two cannot disagree. The second record is gone.
- Reservations are a list without a limit, and a refused one is not in it.

## Seen, 2027-01-01

The same teams in the same order, and one team more: seven level loads and no crash. The pool gave back 593 different
ranges in that time.
