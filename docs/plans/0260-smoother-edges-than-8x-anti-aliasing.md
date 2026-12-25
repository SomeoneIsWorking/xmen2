---
id: 260
title: Smoother edges than 8x anti-aliasing gives
status: planned
created: 2026-12-25
---

The player who asked for anti-aliasing (GitHub issue 15) tried 8x on Windows (D3D12, 1920x1080, graphics card at 15%)
and on 2026-12-25 called the edges 60 to 70% better: comfortable, not perfect.

Their screenshot is of a dark metal base with the party of heroes around a floor grate. Read from it, not yet measured:
Wolverine's bright claws, Storm's hair and the toothed ring under Magneto still step; the black outlines may; the thin
bars of the grate and the plain selection rings look smooth.

1. Find the rough edges: one frozen frame of such a scene at 8x beside the same frame drawn at several times the
   resolution and scaled down. Where the two differ most, name the draws.
2. Fix what is wrong in how those draws are smoothed, if it is. Samples are averaged as stored, so a bright edge on a
   dark floor keeps a visible step; a cut-out texture is tested on one reading of the texture for the whole pixel.
3. Drawing above the window's size and scaling down smooths every kind of edge, shimmer in textures included, and this
   player's card has the room. Worth offering as an extra choice if 1 shows edges that 2 does not reach.
