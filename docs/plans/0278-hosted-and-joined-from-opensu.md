---
id: 278
title: Hosted and joined from openSU
status: done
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
- Report a friend whose version differs: done, see below.
- Asked to join while a level is being played: ask on our own screen first, since unsaved progress is lost.

Two players are what has been tried by code; the game takes four, one code each.

openSU's side is on its main and installed since 2026-12-30; this is to be the first real port on it. Its check without openSU:
from the openSU checkout, `uv run --frozen python -m tools.port_check --online -- <the game and its arguments>`, through
`hidden_run`; `sdk/port` there is the code to start from. Also asked now: `share`, the files a friend may be given. Mods are
other people's work, so the answer names none until it is settled which may be given.

Order: a friend on another version is told so first, then the socket.

## A friend on another version, 2026-12-30

Two machines play together only with the same number in their LAN messages (`kVersion`), which goes up when the game they
share does something one of them would not; 2 comes with the greater room for gear. A friend who came by code hears from the
other machine at once and each second, also with no game to announce. A message with another number, or 15 seconds without
one, shows "Friend must update" or "Update this game" in the lobby's rows and the main menu's (`friend_version`,
`Coordinator::friend_problem`), which is also what openSU is to be told.

Shown on the Ally: this build and 0.5.37 meet by code, each once as the one with the code, and this build says "Friend must
update". Two copies of this build still go into one game (`live_case.py friend-by-code`). 0.5.37 itself says nothing.

## The socket

openSU's port SDK, two files fetched by their hashes, is built into the Linux program (`opensu_link`). What it asks goes to
`OnlineRequests`, which has no menu of its own:

- `host` starts this run with Continue whatever the boot setting is, makes the code, and in the main menu goes into the newest
  save. Without a save it opens New Game, whose difficulty the player chooses.
- `join` in the first `poll` takes the code at once and starts at the main menu, from where the friend's game is followed. A
  level that is being played is left only by the game's own quit question; no keeps it, and openSU is told so.
- `leave` drops the friends. In a running game each player goes on alone; the game's own lost-connection box offers the main menu.
- A friend who does not come into a game, a host whose lobby does not open and a friend with another version all end with a
  reason (`OnlinePlay`, `test_online_play`).
- `share` names nothing: mods are other people's work.

Shown on the Ally with two copies in two networks, steered over the socket (2026-12-30): host from the newest save and from New
Game, join from the main menu's boot and out of a running level (No and Yes), leaving a running game, and openSU's
`port_check --online`. Not seen yet: openSU's own screens with this port.
