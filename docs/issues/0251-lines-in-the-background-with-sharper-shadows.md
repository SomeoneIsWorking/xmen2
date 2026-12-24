---
id: 251
title: Horizontal lines in the background with shadow quality above 512
status: resolved
symptom: On the team menu, horizontal lines appear in the background when Shadow Quality is above 512
state_items: S003
tags: shadows,menu
created: 2026-12-24
updated: 2026-12-24
---

# 0251: horizontal lines in the background with sharper shadows

Reported on GitHub (#14) on 2026-12-23 against v0.5.0 on Windows, as a small matter: a regular grid of dark lines over
the rock wall behind the hero on the team menu, at 1920x1200.

The wall's normals point away from the light. The receiver's sample is moved along the normal to clear its own shadow, and
for such a surface that moves it away from the light, behind itself: the wall fell in and out of its own shadow with each
texel. A surface turned away gets none of that light, so there is nothing for a shadow to take from it. The shadow is now
faded in with how directly the surface faces the light (full from a cosine of 0.25) and not looked up at all where it faces
away (`shadow_visibility` in `src/gpu/shaders/d3d8_fixed.frag`).

The same fault darkened whole rooms at every quality: Genosha's light shines from below, so its floor and walls stood in
their own shadow. They now match the picture with Dynamic Shadows off. Shadows on the ground in the Dead Zone and the jungle
are unchanged.

Moving the sample towards the light instead was tried and dropped: at 512 single triangles of Genosha's walls came out lit
between dark ones.

`--vk-selftest` holds a surface turned away to the same picture with shadows on and off.
