---
id: 214
title: real pads without a serial keep their assignment, and an arriving pad takes a vacant player
status: in-progress
state_items: [S006]
tags: input,controller,android,contribution
created: 2026-12-15
updated: 2026-12-15
---

# 0214 — Serial-less pads and vacant seats

## The request

Contributor PR #6 (tiagomzlima, `pr/controllers`, commit `23ddb829`) wants two things on
Android. First, a USB or Bluetooth pad that reports no serial and no OS path should get a
persistent id, so its player assignment can be saved instead of lasting one session. Second, a
pad that arrives with nothing assigned to it should take the first vacant player without the
assignment screen.

## What the PR does that we keep

- `dinput_pad_make_identities` moves out of `dinput_pad.cpp` into `dinput_pad_identity.cpp`, and
  a real pad with neither serial nor path gets a `product` id: name and model, numbered among
  identical connected units. Virtual pads keep `sdl-session-` ids.
- `assign_arrived_pads` gives a pad seen for the first time a session assignment to the first
  player with no controller, stored reservation or (P2-P4) keyboard. Choosing None afterwards
  sticks for the session.
- `assign_controller` saves a stable pad's seat once the player chooses for it, so the session
  overlay is dropped.

## Landed (2026-12-15)

Since [plan 266](0266-which-device-plays-for-whom.md) only player one gets a pad on arrival, and Start on any other
asks who plays with it.

- b31150d0 (Tiago) is the PR's commit without its `touch_pad.cpp` hunk. That hunk
  stopped touch claiming player one whenever a physical pad was connected,
  against the touch rule in `AGENTS.md`.
- Without that hunk the conflict remained by another route. A pad present at
  startup gets player one as a session assignment, and `claim_player_one`
  backs off from any session assignment. The follow-up marks a seat given on
  arrival (`transient_controller_assign_on_arrival`), and touch takes only
  such a seat. Any later choice of the seat clears the mark.
- Correction: the review said `g_seen_pads` and its helpers were globals with
  external linkage. They are in `player_input.cpp`'s anonymous namespace,
  beside the rest of that file's sync state, so they stay.

Shown on the desktop with a uinput Xbox 360 pad present at startup, touch
controls on AUTO and the user's `autosave0`:

- Player one resolved to the pad's stable id with no assignment made.
- A tap on the drawn Jump control moved player one to the touch pad.

The same run on b31150d0 alone left player one on the pad after the tap
(4/5).

## Still open

The `product` id is only taken by real hardware that reports neither a serial
nor a path. A uinput pad has a path. It still has to be shown on the phone or
tablet with such a Bluetooth pad: the pad takes player one on first launch,
and after a restart it keeps that seat from the saved id.
