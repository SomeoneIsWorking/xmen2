---
id: 302
title: On a wide screen the map ends before the screen does
status: resolved
symptom: zoomed out, a piece of the map is missing at the sides, more or less of it depending on the level
state_items: []
tags: [automap, zoom, widescreen]
created: 2026-12-31
updated: 2026-12-31
---

Reported on GitHub (issue 20) after the fix of issue 294; the player's screen and levels are not known.

The game draws ten cells of 240 units about the middle of the full-screen map, and the zoom scaled that number with
itself. That is 399 to 420 scene units each way, while the corner of a 21:9 screen is 487 off, so corridors ended in
mid-air near the sides. At 16:9 the corner is 392 off and nothing was cut.

The number now comes from the screen's size and the map's scale, so it reaches the corners at any zoom and turn. The
vertices are not the limit: the largest of the game's 109 maps needs 12219 of 32768. Seen in
`act2/monument/monument2` on a 21:9 window at the farthest zoom, all of it shown as explored.
