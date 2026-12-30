---
id: 293
title: The mouse wheel does nothing in the menus
status: resolved
symptom: Turning the mouse wheel neither zooms the automap nor scrolls the Options screen.
state_items: []
tags: [input, mouse, menus]
created: 2026-12-30
updated: 2026-12-30
---

Cause: the event pump turned SDL's mouse moves and buttons into window messages and dropped its wheel events, so
`WM_MOUSEWHEEL` never reached the game's window callback (0x005faa20) and no menu's `onMouse` ever saw a turn.

Fix: `win32_mouse_wheel` posts it, steps that arrive together adding up. The game takes the
pointer's place from the last move, not from the message. `/ui/wheel` on the control channel
turns the wheel inside the game.
