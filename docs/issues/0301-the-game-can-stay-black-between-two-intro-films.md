---
id: 301
title: The game can stay black between two intro films
status: resolved
symptom: black screen after an intro film, the game goes no further
state_items: []
tags: [movies, startup, threads]
created: 2026-12-30
updated: 2026-12-30
---

Seen once, in the Windows build under Wine on a busy PC: black after the second film, for good.

## Cause

The film library drives its threads from a one-shot timer that re-arms itself. Closing a film sets a flag, and the timer stops at
its next tick, killing the timer id the library stored last (`libCriMovie` 0x10003062). A film opened before that tick has
already stored its own timer there, so the old tick kills the new film's timer. Its threads then wait for a tick that never comes.
Windows ticks on a thread of its own while the next film is being opened; here ticks run only where the game reads the clock.

## Fix

Setting a timer first runs a pending one-shot tick of the same callback (`finish_last_tick`, `src/native/winmm.cpp`).
