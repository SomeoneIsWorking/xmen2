---
id: 278
title: Hosted and joined from openSU
status: planned
created: 2026-12-29
---

# 0278: hosted and joined from openSU

Asked for on 2026-12-29: online play becomes part of openSU's port SDK, so openSU can offer hosting and joining for
ports, and this game is likely the first, because it already connects friends by a code. The contract is openSU's
`docs/design/port-sdk.md`, "Playing online"; it comes after openSU's own steps (its 601, 602 and 612).

## What the port needs

- Read `start` from openSU's hello before the first screen: `host`, or `join` with a code.
- Host: start the newest save, or a new game without one, and make a code. The friend's arrival re-forms the running
  campaign as a lobby, as drop-in does today (`SessionDirector`).
- Join: take the code at once, show the loading picture until the front end is up, then follow the friend's game
  (`Coordinator::follow_friend`).
- Report where it stands, the players, and failures in words.
- Report a friend whose version differs. Today a LAN message from another version is dropped without a word.
- Asked to join while a level is being played: ask on our own screen first, since unsaved progress is lost.

Two players are what has been tried by code; the game takes four, one code each.

openSU's side is on its main and installed since 2026-12-30; this is to be the first real port on it. Its check without openSU:
from the openSU checkout, `uv run --frozen python -m tools.port_check --online -- <the game and its arguments>`, through
`hidden_run`; `sdk/port` there is the code to start from. Also asked now: `share`, the files a friend may be given. Mods are
other people's work, so the answer names none until it is settled which may be given.

Order: a friend on another version is told so first, then the socket.
