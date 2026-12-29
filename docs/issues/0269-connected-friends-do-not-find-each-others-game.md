---
id: 269
title: Two friends connected by code do not get into one game
status: resolved
symptom: Both see "1 friend joined"; the list of games then stays empty and nothing says what to do next
state_items: [S023, S026]
tags: online,lan,ui
created: 2026-12-29
updated: 2026-12-29
---

# 0269: connected friends do not find each other's game

Reported on 2026-12-28 and 2026-12-29 by four players (GitHub issue 17, YouTube, RecompLauncher), on Windows, with
logs of both sides in the GitHub issue. The player with the code asks whether pasting it should put them in a lobby.

## What the logs show

- The code works: the two machines connect directly within a second, in every try that pasted one.
- The one who pasted then opens Join Game and waits 13 to 16 seconds on an empty list, four times.
- A second code while the first meeting still runs is refused with "a meeting is already running".

## Cause

Connecting only opened a road between the two machines. Nothing joined them in the game: the friend had to open Join Game
and search while the host's lobby was up, and the retail search asks by broadcast, which a friend's address by code does
not get. Neither screen said that the maker of the code has to host.

## Fix

- The friend who entered the code is taken into the host's lobby as soon as it opens (`src/native/lan_coordinator.cpp`,
  `follow_friend`; who goes to whom is `should_join_friend` in `src/net/lan_presence_policy.cpp`). A presence message
  now says whether it came from a friend by code.
- The host's row says "1 joined / Host now", the friend's "Joined / Wait for host", and the friend's main menu "Waiting
  for friend".
- Entering a code while another meeting still runs replaces that one.

`tools/live_case.py friend-by-code` runs two copies in two networks of their own, connects them by code, hosts on one and
presses nothing on the other: both load the first level in one session.
