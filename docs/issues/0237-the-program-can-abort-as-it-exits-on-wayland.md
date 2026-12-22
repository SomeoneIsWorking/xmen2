---
id: 237
title: the program can abort as it exits on Wayland
status: open
symptom: the test vk_frame_path fails with "Subprocess aborted" after all its checks passed; "Tried to add event to destroyed queue"
state_items: [S003]
tags: wayland,sdl,exit,tests
created: 2026-12-23
updated: 2026-12-23
---

# 0237: an abort after the last line of a run

`x2native --no-window --vk-selftest` on a Wayland desktop, with an empty driver cache and two copies
running at once, aborted in 9 of 20 runs of the build before issue 0236's change and in 10 of 20 after
it. All 16 self-tests had passed.

The stack is SDL's Wayland event thread in `wl_display_read_events`, which libwayland aborts for an
event on a queue that has been destroyed. So the graphics driver's queue goes while SDL's thread still
reads the display.

Not known: whether a game closed by a player ends this way too, and which of the window, the device
and SDL has to be shut down in another order.
