---
id: 294
title: Zoomed out, the map loses a side of the level
status: resolved
symptom: zooming out on the full-screen map takes parts of it away; at the farthest about half is left
state_items: []
tags: [automap, zoom, limits]
created: 2026-12-30
updated: 2026-12-30
---

Reported on GitHub (issue 20) for the zoom of 0.5.31.

The game builds the map from one side of the level to the other into an array of 8192 vertices and drops what does not
fit. At the game's own scale the cells near the middle stay below that. Zoomed out the map takes four times as many:
12217 in the middle of `act2/monument/monument2`, so the last third was missing.

Fixed by making the array 32768 vertices where the game creates it (`src/native/game_limits.cpp`). Seen in that level at
the farthest zoom, with every part shown as explored: the old number cuts the level off, the new one shows all of it.
