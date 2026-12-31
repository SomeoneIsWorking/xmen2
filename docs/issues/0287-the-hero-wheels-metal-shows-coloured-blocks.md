---
id: 287
title: The hero wheel's metal shows coloured blocks
status: resolved
symptom: The X in the middle of the hero wheel and the ring around it show green, pink and cyan blocks in place of grey metal, on Windows
state_items: [S003]
tags: [rendering, textures, hud, windows]
created: 2026-12-30
updated: 2026-12-31
---

GitHub issue 22, 2026-12-30, with a picture; the clips of issue 21, by the same player, show a faint
version of it. On Linux the wheel is clean. The player's overlay says D3D12, but the port draws with Vulkan on Windows
too: its shaders are only in Vulkan's format, so SDL has no other choice.

The metal reflects a cube picture, `UI/hud/m_playercross_pc.IGB`: six faces of 64x64 in DXT3. In the player's picture only
some blocks of it are wrong, so a face holds other data in part, or a smaller level of it was never filled.

Ruled out, 2026-12-30:

- Levels never filled: the game fills all seven levels of all six faces, compressing the smaller ones itself.
- Wrong contents: the Windows build under Wine and the Linux build hand over the same bytes for this cube and for the 98
  pictures both runs loaded, and no level of the cube holds green, pink or cyan.
- Wrong use of Vulkan: the validation layer with its synchronisation checks reports nothing from start into play.

So the bytes are right when the port hands them over, and what is left is the player's graphics card or driver. The
"D3D12" on the overlay fits Microsoft's Dozen, a Vulkan driver on top of Direct3D 12 that SDL takes only when the card's
own driver will not do; that is a guess. The log names the card and driver since this day, so a bug report tells. Next:
which card and driver it is (asked for in the answer on issue 22), then a run on such a card.
Iceman's and Rogue's textures (issue 270) were also reported from Windows and may be the same.

The player answered on 2026-12-30: still wrong in the newest version. Their logs end on 28 December, before the card was
named in them, but show uploads being lost while a level loads in a minimised window (issue 0298), which leaves a face
with other data in part. To ask once a version with that fix is out: whether the icon is right in it, and the card.

Resolved with issue 0309, 2026-12-31: the smaller sizes are compressed by the game on the x87 stack, and values the
host's code left on it turn the colours. The runs above compared bytes on machines where nothing is left there.
