---
id: 243
title: Act 3's military level stops the game as it loads
status: resolved
symptom: loading act3/military/military1 aborts with "the engine called IDirect3DDevice8::CreatePixelShader"
state_items: []
tags: d3d8,crash,campaign
created: 2026-12-23
updated: 2026-12-23
---

Found by loading campaign levels one after another; in v0.5.9 and before it.

libIGSg.dll holds the game's four pixel shaders, all ps.1.1, and the host had no `CreatePixelShader`, so the first shiny
surface that uses one aborted the run. In military1 it is `v0 * t0 + t1 * t2`: a base texture, the same one as its gloss,
and a sphere-mapped reflection.

`src/d3d8/d3d8_pixel_shader.cpp` knows that program and its untextured form by their tokens, and
`d3d8_texture_stage1_lower` draws them as a second texture combined with `GPU_TEXOP_ADD_GLOSSED`. The other two blend by a
constant as well and have not been seen in use; creating one is refused as D3D would, with its tokens in the log, instead of
ending the game. `--d3d8-selftest` and `--vk-selftest` cover both.
