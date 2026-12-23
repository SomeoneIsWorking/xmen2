---
id: 242
title: A run that photographs every frame takes 9 MB of graphics memory per frame
status: resolved
symptom: X2_SHOT_EVERY=1 at 1080p reaches 2.9 GB after 336 frames and then loses the device
state_items: []
tags: gpu,tools
created: 2026-12-23
updated: 2026-12-23
---

`gpu_device_headless_read` made and released a transfer buffer for each photograph, and SDL gave none of them back to the
driver. It now reads through `gpu_readback_texture_rgba`, which keeps one buffer between reads: 243 MB at frame 227 and at
frame 651. Play without `X2_SHOT` never came here and stayed at 295 MB.
