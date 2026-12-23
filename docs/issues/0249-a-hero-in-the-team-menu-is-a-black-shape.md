---
id: 249
title: In the team menu the hero in front of another is a black shape
status: resolved
symptom: on the first hero's details another hero stands in front of the camera and is solid black
state_items: []
tags: gpu,rendering,menu
created: 2026-12-24
updated: 2026-12-24
---

Seen while reproducing GitHub issue 14. It happens with the keyboard as with a pad.

That hero stands wholly before the camera's near plane, where D3D8 draws nothing of it. The pipelines did not turn SDL's depth
clip on, which makes SDL clamp instead: the skin and then its black outline hull were both flattened onto the near plane, and
the hull, drawn later, covered the skin.

`gpu_pipeline.cpp` turns the clip on for model-space draws. Screen-space draws keep the clamp: the game's pointer has a depth
of -0.1. The `near clip` GPU self-test draws both and fails without the change.
