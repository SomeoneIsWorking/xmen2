---
id: 258
title: joining a LAN game before any key or pad press crashes the game
status: resolved
symptom: "the joining machine dies with SIGSEGV at 0 in igControllerManager::getController as it enters the host's lobby"
state_items: S023
tags: lan,multiplayer,crash,touch
created: 2026-12-25
updated: 2026-12-25
---

# 0258 — joining a LAN game before any key or pad press crashes the game

Seen on 2026-12-25 with this PC hosting and the Ally joining over Wi-Fi: the Ally had heard the host,
followed its re-formed lobby and connected, then died.

The game seats a local player on the controller used last. With none used, which a tap on the Join
row leaves it at, it searches a controller list it never fills and reads through a NULL pointer
(`external/xmen2-decomp/docs/notes/co_op_participation.md`, "Seating a player").

`src/native/controller_seat.cpp` answers that search with the first free local controller.
`tools/live_case.py lan-join-untouched` joins with no input ever sent to the guest.
On 2026-12-25 the build without it crashed in that case, and the build with it put both games on
`act1/insect/insect2` as a session of two.
