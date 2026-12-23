---
id: 237
title: the GPU self-test can abort as it exits on Wayland
status: resolved
symptom: the test vk_frame_path fails with "Subprocess aborted" after all its checks passed; "Tried to add event to destroyed queue"
state_items: [S003]
tags: wayland,sdl,exit,tests
created: 2026-12-23
updated: 2026-12-23
---

# 0237: an abort after the last line of a self-test

`x2native --no-window --vk-selftest` on a Wayland desktop, with an empty driver cache and two copies
running at once, aborted in 9 of 20 runs of the build before issue 0236's change and in 10 of 20 after
it. All 16 self-tests had passed.

The stack is SDL's Wayland event thread in `wl_display_read_events`, which libwayland aborts for an
event on a queue that has been destroyed. So the graphics driver's queue goes while SDL's thread still
reads the display.

## Cause and fix

The last self-test, `gpu_frame_draw_selftest`, destroyed its window while the GPU device still held a
swapchain on it. The driver's Wayland objects outlived the surface: libwayland listed 12 of them as
"still attached" in every run, and aborted when an event for one arrived later. The test detaches the
window first now, and none is left (32 runs of 32, in a headless KWin). `vk_frame_path` fails on that
message.

The game is not affected: its `DestroyWindow` has always detached the window first.
