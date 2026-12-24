---
id: 254
title: A brightness slider
status: done
created: 2026-12-24
---

# 0254: a brightness slider

Asked for on GitHub (#15) by a player, and the user wants it built.

Options > Video > Brightness is a bar like the two volumes: a step of the keyboard or the controller, a click or a drag.
`video.brightness` goes from 50 to 150 percent in tens, and 100, the middle and the default, is the game's own picture.

- `src/gpu/gpu_brightness.{h,cpp}` puts the finished picture through a power curve before it is shown, so black stays black,
  white stays white and the dark parts move most. At 100 there is no pass and no cost. The port's touch controls are drawn
  after it.
- `PortRowKind::Slider` is a row of the port's own with a bar. It is drawn with the game's own volume bar, borrowed from the
  Audio page (`options_volume_bar.cpp`).

`--vk-selftest` checks a dark grey at both ends and the default; `tools/live_case.py options-rows` steps the slider with the
keyboard and taps it on a phone's screen.
