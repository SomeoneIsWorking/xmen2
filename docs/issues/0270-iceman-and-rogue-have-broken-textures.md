---
id: 270
title: Iceman's and Rogue's textures are broken
status: investigating
symptom: Players report broken textures on Iceman and on Rogue
state_items: [S003]
tags: rendering,textures
created: 2026-12-29
updated: 2026-12-29
---

# 0270: Iceman and Rogue have broken textures

Reported three times by 2026-12-29 (Quiver and YouTube), without pictures. First step: look at both heroes in every
costume here, with the released build and with its defaults.

## Ruled out, 2026-12-29

- The nine costumes load and look right in play (`live_case.py hero-skins`) and Iceman does on the team menu at
  3750x2110, with and without 4x anti-aliasing.
- The two heroes' model files have the same parts, texture format and size as the other heroes'.
- The black hand-like shape on Iceman's arm is his own armband with its ribbons (texture of `Actors/0801.IGB`).

The Quiver report is from Windows, v0.5.27. Next: the player's answer to which costume and what it looks like. Not looked
at yet: Rogue on the team menu, both heroes' powers, and a real Windows graphics driver.

## A possible cause, 2026-12-29

A costume from a mod could be refused and then drawn with another hero's texture (issue 0284, fixed after 0.5.29). It fits
if the players use costume mods for these two heroes; the game's own costumes do not use that format. To ask the players.

Another possible cause, 2026-12-30: pictures lost while a level loads in a minimised window (issue 0298).
