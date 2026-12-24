---
id: 251
title: Horizontal lines in the background with shadow quality above 512
status: open
symptom: On the team menu, horizontal lines appear in the background when Shadow Quality is above 512
state_items: S003
tags: shadows,menu
created: 2026-12-24
updated: 2026-12-24
---

# 0251: horizontal lines in the background with sharper shadows

Reported on GitHub (#14) on 2026-12-23 against v0.5.0 on Windows, as a small matter. Not reproduced yet; shadows have
changed a good deal since that version.

The reporter's picture (team menu, Gear tab, keyboard, 1920x1200) shows a fine, regular grid of dark lines, horizontal
and vertical, over the lit rock wall behind the hero, in the upper left. The ground, the hero and the rest of the wall
are clean. That is the pattern of a surface shadowing itself: the wall stands nearly edge-on to the light, and each
shadow texel covers more depth than the bias allows. Look first at the bias and the normal offset for a wall at that
angle, at each quality on the current build.
