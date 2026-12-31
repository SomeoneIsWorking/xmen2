---
id: 296
title: Shadows flicker and disappear too early
status: resolved
symptom: some shadows vanish while they should still be seen
state_items: []
tags: [shadows, rendering]
created: 2026-12-30
updated: 2026-12-31
---

Reported on GitHub (issue 22, 2026-12-30) by a player on Windows, version not said, with a clip that has not been
opened. The player also runs a
trainer, a program that changes the game's memory, which is unlikely to touch shadows.
A second comment calls it a very visible flicker, about twice as bad in New York.

## Cause

1. The shadow map's texels were placed relative to the camera, so every shadow edge crawled as the camera moved.
2. The game does not draw what stands outside the picture, so a house's shadow was gone the moment the house was.
3. A level's lamps reach the renderer as directional lights too, and the first one drawn was taken for the sun. The
   light's direction changed from frame to frame, most in New York, which has many lamps.

## Fix

- The texels are placed relative to the scene, through the camera's matrix from the game's own view stack.
- A box outside the view is still walked when its shadow falls into it. The shadow is followed for the box's own
  height and 100 units more, not for a fixed length: 1000 units for each quadrupled the draws of New York, this adds
  about half (75k to 118k in 5 s).
- A scene without a sun is lit from straight above. A low sun is raised to 45 degrees, or a street's houses darken all of it.

Seen on the PC in New York, Savage Land, Jungle, Madripoor, Egypt and Genosha. Not looked at on a phone.

## Again in 0.5.43 (GitHub issue 22, 2026-12-31)

The light and the camera were taken from the first draw of a frame that carried a sun, and whatever was drawn before that
draw cast no shadow in that frame. The order of the draws changes with the camera, and in New York most of them carry
lamps only, so shadows came and went.

The game's scene keeps the level's own lights apart from its lamps and picks them before it draws anything, and its camera
is set by then too. The port takes both there (`scene_render_override.cpp`), so every solid draw of the scene casts and
receives, whatever comes first. Nothing is guessed from a light's length any more, and draws outside that scene, as a
menu's, take no part.
