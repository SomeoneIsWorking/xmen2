---
id: 260
title: Smoother edges than 8x anti-aliasing gives
status: done
created: 2026-12-25
---

The player who asked for anti-aliasing (GitHub issue 15) tried 8x on Windows (D3D12, 1920x1080, graphics card at 15%)
and on 2026-12-25 called the edges 60 to 70% better: comfortable, not perfect.

Their scene is the start of `act0/tutorial/tutorial1`. Drawn at 1920x1080 with 8x beside 3840x2160 with 8x scaled down:

- The outlines, capes, railings, hair and claws are as smooth at 8x as in the larger picture.
- What still steps is painted in textures: floor seams, stair stripes, ledge trim, the holes of the seat, the grate and
  the selection rings. Several samples share one colour a pixel, so only the edges of shapes gain from them.
- 16x anisotropic and trilinear filtering forced on every texture changed nothing visible there.

Options > Video > Smooth Textures (`video.smooth_textures`, off by default) colours every sample by itself: the pixel
stage is compiled a second time with its inputs read at the sample (`X2_EVERY_SAMPLE` in `d3d8_fixed.frag`), and
`gpu_multisample_every_sample` picks it for the pipelines. It does nothing with anti-aliasing off. The browser build has
no such row, since its shader converter has no sample interpolation.

It comes close to the scaled-down picture. The cost is that many times the pixel work: on the ROG Ally at 1920x1080 and
8x the graphics chip went from 47% to 96% busy, with a median frame of 17.0 ms.

Shown: `--vk-selftest` draws an edge painted in a texture with it on and off; `live_case.py options-rows` turns it on in
the menu; the scene above on the Ally. Not looked at on macOS or a phone.
