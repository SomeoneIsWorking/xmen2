---
id: 236
title: the first enemy or power of a session stops the frame to compile its graphics state
status: resolved
symptom: a fight stutters as it begins, and again when an effect is first seen; every start of the game repeats it
state_items: [S018]
tags: performance,gpu,android,hitch
created: 2026-12-23
updated: 2026-12-23
---

# 0236: pipelines were compiled in the middle of play

Found while looking for the phone's fight dips (issue 0220).

## Cause

A Vulkan pipeline holds everything a D3D8 render state call changes. `gpu_pipeline_for` built one the
first time a draw asked for its combination, on the render thread. SDL's Vulkan backend passes no
pipeline cache, so unless the driver keeps one the next start compiles them all again. On this PC
with an empty driver cache, the test fight of issue 0220 built 29 in a run. Most fell in loading;
the enemies' and their effects' fell on the frames that first showed them, 25-76 ms each.

## Fix

The game builds them ahead on a thread of its own from the first draw on
(`gpu_pipeline_store`, `gpu_pipeline_warmup`). It knows them from a list the port ships
(`src/gpu/gpu_pipeline_seed.inc`, from one level of each environment with every hero's powers) and
from the player's own play: one it had to build is added to `derived/pipelines.txt` beside the saves.
A draw takes the finished pipeline, waits when it is being built at that moment, and builds it itself
when the thread has not come to it. On the ROG Ally with an empty driver cache,
the start into a level built 21-25 on the render thread before and 3 after, those at the first frames;
it took as long as before (2.4 s before, 2.2-3.0 s after). The browser build has no
such thread.

Not measured on a phone.
