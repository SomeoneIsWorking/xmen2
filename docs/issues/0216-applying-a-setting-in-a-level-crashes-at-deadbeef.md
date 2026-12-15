---
id: 216
title: applying a setting in a level crashes at guest 0xdeadbeef
status: resolved
symptom: "SIGSEGV at guest 0xdeadbeef in the menu manager's wait (0x005db270, at 0x005db2a5) after Options saves in a level"
state_items:
tags: options,menus,overrides,contributor
created: 2026-12-15
updated: 2026-12-15
---

# 0216 — applying a setting in a level crashes at guest 0xdeadbeef

## Observed

Reported and fixed by Tiago in PR #5, on Android: applying a setting in a
level ended in a SIGSEGV at the guest arena base plus `0xdeadbeef`, in frame
`0x005db270` at `0x005db2a5`.

## Cause

`saveoptions` (registered at `0x005f4b2d`, callback `0x005f1c70`) ends in
`0x005cb5a0`, which sets bit 0 of the Options menu's `+0x18e4`. The next
update of CMenuOptions then takes the wait path. The port overrides that
update (`src/native/options_menu_no_advanced.cpp`). The override pushed the
wait's two zero arguments and then looked up the menu manager with a guest
call from the same ESP. That call's `0xDEADBEEF` return address overwrote the
second argument. The wait passes that argument to the console as a command
string at `0x005db2a5`.

## Fix

a01791fb (Tiago): the manager is looked up before the pushes.
`test_options_menu_no_advanced` models the guest-call contract and fails
without the fix.

## Proof in the product

On 2026-12-15, with the user's `autosave0` in a level on the desktop build,
the run went:

1. PDA, then Options.
2. Changed a row.
3. Ran `/console?command=saveoptions`.

A temporary log line in the wait branch fired with manager `0x2707d678`, and
the game answered `/status` afterwards. The run used an ad hoc script, not a
standing case.
