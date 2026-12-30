---
id: 287
title: The hero wheel's metal shows coloured blocks
status: investigating
symptom: The X in the middle of the hero wheel and the ring around it show green, pink and cyan blocks in place of grey metal, on Windows with Direct3D 12
state_items: [S003]
tags: [rendering, textures, hud, windows]
created: 2026-12-30
updated: 2026-12-30
---

GitHub issue 22, 2026-12-30, with a picture; the clips of issue 21, by the same player, show Direct3D 12 and a faint
version of it. On Linux with Vulkan the wheel is clean.

The metal reflects a cube picture, `UI/hud/m_playercross_pc.IGB`: six faces of 64x64 in DXT3. In the player's picture only
some blocks of it are wrong, so a face holds other data in part, or a smaller level of it was never filled.

- The upload ring and SDL's Direct3D 12 upload were read and look right.
- Next: which levels of that cube the game fills (one short run), then the Windows build on Direct3D.
- Iceman's and Rogue's textures (issue 270) were also reported from Windows and may be the same.
