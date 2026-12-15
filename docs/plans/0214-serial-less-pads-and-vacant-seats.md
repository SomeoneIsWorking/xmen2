---
id: 214
title: real pads without a serial keep their assignment, and an arriving pad takes a vacant player
status: open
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

## Why it did not land as is (2026-12-15)

- `touch_pad.cpp` stops touch claiming player one whenever any physical pad is connected. That
  contradicts the touch rule in `AGENTS.md`: the device the player is touching now decides. With a
  pad plugged in, a contact under a drawn control would feed a virtual pad no player owns.
- `g_seen_pads`, `player_is_vacant` and `assign_arrived_pads` are namespace-scope globals and free
  functions with external linkage. The arrival memory belongs in an owner class inside the
  player-input layer.
- Neither behaviour can be shown here: it needs a real pad that reports no serial and no path (an
  Android Bluetooth pad), and no such pad and device pair is reachable.

## To land

Keep Tiago as author of the identity and arrival changes, drop the `touch_pad.cpp` hunk, and
move the arrival state into an owner. Then show it on the phone or tablet with a Bluetooth pad:
the pad takes player one on first launch, and after a restart it keeps that seat from the saved
id.
