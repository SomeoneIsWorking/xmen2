---
id: 287
title: The hero wheel's metal shows coloured blocks
status: investigating
symptom: The X in the middle of the hero wheel and the ring around it show green, pink and cyan blocks in place of grey metal, on Windows
state_items: [S003]
tags: [rendering, textures, hud, windows]
created: 2026-12-30
updated: 2026-12-30
---

GitHub issue 22, 2026-12-30, with a picture; the clips of issue 21, by the same player, show a faint
version of it. On Linux the wheel is clean. The player's overlay says D3D12, but the port draws with Vulkan on Windows
too: its shaders are only in Vulkan's format, so SDL has no other choice.

The metal reflects a cube picture, `UI/hud/m_playercross_pc.IGB`: six faces of 64x64 in DXT3. In the player's picture only
some blocks of it are wrong, so a face holds other data in part, or a smaller level of it was never filled.

- The upload ring was read and looks right.
- Next: which levels of that cube the game fills (one short run), since memory never
  filled holds leftovers with some drivers and zeros with others.
- Iceman's and Rogue's textures (issue 270) were also reported from Windows and may be the same.
