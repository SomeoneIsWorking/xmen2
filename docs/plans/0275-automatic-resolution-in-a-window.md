---
id: 275
title: The automatic resolution follows a desktop window too
status: in-progress
created: 2026-12-29
---

# 0275: automatic resolution

Asked for on 2026-12-29 for all ports: the resolution setting has "Auto", which is the default and follows the window's
real pixel size live: resize, full screen, another display, display scaling, a phone's rotation. A size the player chose
stays. With an upscaler on, the output is the window's size and the game renders at the size its quality needs; this port
has no upscaler.

Before, "Native", the default, did this only where the window is the whole display (Android, borderless, full screen). In a
desktop window it kept the stored width and height, so dragging the window's edge only stretched the picture
(`src/presentation/render_size.cpp:surface_size`).

## Built

- "Auto" replaces "Native". With a live window it is always that window's pixel size, once a drag has held still for
  120 ms; below 640x480 the picture is scaled instead (`render_size.cpp`, `live_resolution.cpp`).
- The window asks for the display's real pixels (`SDL_WINDOW_HIGH_PIXEL_DENSITY`) and is sized in the display's points,
  so display scaling costs no sharpness. A window that already has the size is not placed again.
- `/ui/resize` gives the window another size; `live_case.py native-resolution` reads the rendered size after it.

Seen by `native-resolution` on a display at 250% scaling: the window, its resize, borderless and full screen. Not seen: a
phone's rotation with this build.
