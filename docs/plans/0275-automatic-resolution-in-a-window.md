---
id: 275
title: The automatic resolution follows a desktop window too
status: planned
created: 2026-12-29
---

# 0275: automatic resolution

Asked for on 2026-12-29 for all ports: the resolution setting has "Auto", which is the default and follows the window's
real pixel size live: resize, full screen, another display, display scaling, a phone's rotation. A size the player chose
stays. With an upscaler on, the output is the window's size and the game renders at the size its quality needs; this port
has no upscaler.

Today "Native", the default, does this where the window is the whole display (Android, borderless, full screen). In a
desktop window it keeps the stored width and height, so dragging the window's edge only stretches the picture
(`src/presentation/render_size.cpp:surface_size`).

## To do

- In a window, take the live window's pixel size once it exists, without setting the window back to it: its size is in
  the display's points, which are not pixels with display scaling.
- Call the choice "Auto".
- A live case that resizes the window and reads the rendered size.
