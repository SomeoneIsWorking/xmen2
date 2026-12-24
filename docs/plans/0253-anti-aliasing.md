---
id: 253
title: Anti-aliasing as a video option
status: done
created: 2026-12-24
---

A player asked on GitHub (issue 15) for smoother edges: the port has no FSAA option and everything looks spiky to them.
The user decided on 2026-12-24 to add the option.

- Options > Video > Anti-aliasing: Off, 2x, 4x, 8x. Only what the graphics card has is offered, and a change shows at
  once. Off by default, so nobody's picture or speed changes. The setting is `video.anti_aliasing`.
- The scene is drawn with several samples a pixel and averaged when its pass ends (`src/gpu/gpu_multisample.{h,cpp}`).
  The HUD and text the game draws are in the same pass; what the port draws over the finished frame is not.
- That alone smooths only the edges of triangles. Leaves, fences and hair are cut out of a texture by the alpha test, so
  the pixel shader (`d3d8_fixed.frag`) tests each sample and gives the pixel the mask of those that pass.
- The number of samples is part of every pipeline, so a change drops them and builds the known ones again on their
  thread.
- The browser page has it for triangles only: its shader converter has no sample mask.

Shown: `--vk-selftest` draws an edge of each kind at 2x, 4x and 8x and with it off, with a clear in the middle of the
frame; `live_case.py options-rows` changes it in the menu; Dead Zone 2 off and at 4x beside each other. Not looked at on
macOS or a phone.
