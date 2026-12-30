---
id: 289
title: Zoom for the automap
status: in-progress
created: 2026-12-30
---

Asked for on GitHub (issue 20, 2026-12-30): zoom in and out on the automap. Mouse wheel, the triggers and two fingers;
the map's scale is a value of `CMenuAutoMap` (decomp, `docs/notes/menus.md`, "The automap"). The drag on touch already
goes by that scale. The small map in play stays as it is.

Built 2026-12-30 (`src/native/automap_zoom.*`): the wheel, two fingers, and the right stick up and down. The triggers were
left out because the stick already turns the map left and right. Panning covers the same way on the screen at every zoom,
and the Rotate prompt names the zoom too. Seen in the game: the camera keys, the right stick, two
fingers and the mouse wheel (from 0.5.32, issue 0293). Not yet: a phone.

The side of a large level that went missing when zoomed out is issue 0294.
