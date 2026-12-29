---
id: 284
title: A modded hero wears another hero's texture
status: resolved
symptom: A hero added by a mod is drawn with the texture of whoever was drawn before, such as Iceman's blue
state_items: [S003]
tags: rendering,textures,mods
created: 2026-12-29
updated: 2026-12-29
---

# 0284: a modded hero wears another hero's texture

Found with a Cable mod for the 2005 game (plan 0272). Its costumes are stored with a palette, which the game turns into
A1R5G5B5. The port told the game it has that format and then refused every such texture, so the draw kept the last one.

R5G6B5, X1R5G5B5, A1R5G5B5, A4R4G4B4 and A8 are now expanded to BGRA8 when they are uploaded, as R8G8B8 was
(`src/gpu/gpu_texture_format.cpp`). Cable has his own colours on the team menu, on his page and in play.
