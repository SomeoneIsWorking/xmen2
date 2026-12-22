---
id: 220
title: Fights dip on the phone
status: investigating
symptom: On the HONOR phone the frame rate drops during fights; ordinary walking is better
state_items: S010, S018
tags: performance,android,combat
created: 2026-12-22
updated: 2026-12-22
---

# 0220 — Fights dip on the phone

Reported by the user on 2026-12-22 for the HONOR phone. The phone then held 0.2.0, built on
2026-11-03, so that is most likely where the dips were seen. Related: 0201 (ordinary gameplay on the
same phone), 0194, 0182, 0187, 0141.

## What the phone's own log shows

The user's session of 2026-12-20 on 0.2.0, 1554x720, one heartbeat every 5 s:

- Typical play has a median frame of 20-28 ms. The worst stretch, 12:59:36 to 13:00:16, has a median
  of 31-49 ms and a p99 up to 58.7 ms.
- In that stretch no block was translated, no code was evicted, no hand-off waited longer than 1 ms
  and the swapchain wait stayed at 0.18 ms. The engine enters about the same number of blocks per
  second at 25 fps as at 50, so the dip is guest CPU work per frame.
- Draws per frame rise from about 250 to 350-450.

Between that build and v0.5.0 nothing changed on these paths except that the game now renders at the
screen's native size.

## The repeatable fight

The autosave's party in `act1/deadzone/deadzone2` against ten invulnerable `_ms_ss_mikhailranger_a`,
with attacks and powers from the pad, hidden, 20 s after a 20 s idle window in the same place.
Instructions retired per frame on the main thread, x86-64, `perf record -e instructions:u`. Two runs
of one build differ by about 2%.

| | idle | fight |
|---|---|---|
| v0.5.0 | 34.8-37.9 M | 79.1-79.2 M |
| with the native sweep | 33.5-34.0 M | 52.1-53.2 M |

## Causes removed

- **The swept collision trace** (`0x005fd0f0`, decomp `docs/notes/collision.md`). Every character
  moves and finds the ground through it. A fight frame tested about 2,200 triangles at about 11,000
  instructions each, every x87 instruction and every vector helper on its own. It is a native
  override now, box walk and triangle test, with the guest keeping what a hit does.
  `collision.sweep_verify` matched every box, every walk without a hit and 8,388,608 triangles of the
  fight against the guest's bodies, bit for bit.
- **The scripted-event queue's bookkeeping** (`cutscene_event_player.cpp`). Every effect, sound and
  delayed hit of a fight goes into it. Each insertion read and checked the whole queue twice and
  compared the two lists pair by pair, for a cutscene watcher that only exists during a cutscene, and
  every frame checked the whole queue again before asking whether anything was due. An unwatched
  insertion is the guest's alone now, and the queue is checked when an event is about to run: about
  520,000 instructions per fight frame before, about 240,000 after, of which the insertion's 193,000
  are gone whole. `test_cutscene_event_player` and the `cutscene-skip` live case pass.
- **The map** (`0x0059fa70`, decomp `docs/notes/hud.md` "Minimap"). All of its vertices, about 720 in
  the test fight, are built again on every frame it is on, fighting or not, and each asked the fog up
  to five times and the distance once through calls and x87. Native now (`automap_mesh.cpp`), with the
  same vertices written: main thread 33.6-34.0 M instructions per idle frame before, 29.3 M after, and
  52.1-54.4 M per fight frame before, 48.8 M after; by the ARM estimate 13.8 M to 9.2 M of guest code
  on an idle frame and about 4.6 M less on a fight frame. `automap.mesh_verify` matched 4,194,600
  vertices with the guest's.
- **Quaternions and points** (`ig_animation_math.cpp`: libIGMath's `slerp`, `getRotationMatrix`,
  `transformPoint`, `transformPoints`). Several per bone of every animated character, and per vertex
  of the trails, each up to 130 x87 instructions through a block exit and back. Native, and called
  from inside the translated CALL: 48.8 M main-thread instructions per fight frame before, 44.5 M
  after, 29.3 M to 27.6 M idle; by the ARM estimate 21.1 M of guest code per fight frame to 16.0 M.
  `math.animation_verify` matched 2,097,152 answers with the guest's.
- **The animation decoder** (`enbaya_decoder.cpp`, decomp `docs/notes/animation.md`). A playing
  animation moves every track by its velocity on each of its steps, and every bone asks for the two
  poses around the time. An animation that starts over runs all its steps up to that time in one
  frame, so its cost comes in lumps. The step and the question are native: by the ARM estimate
  620,000-940,000 instructions of guest code per fight frame before, 220,000 after.
  `animation.decoder_verify` matched 1,048,576 answers with the guest's.
