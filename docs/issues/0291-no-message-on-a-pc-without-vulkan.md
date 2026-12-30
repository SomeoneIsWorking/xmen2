---
id: 291
title: A PC without Vulkan gets no message
status: resolved
symptom: On a PC whose graphics driver has no Vulkan the game does not say why it cannot start
state_items: [S001]
tags: [gpu, startup]
created: 2026-12-30
updated: 2026-12-30
---

The port draws with Vulkan on Windows, Linux and Android. When no device could be made it wrote a log line and handed the
game a failed `CreateDevice`.

Now `no_graphics_quit()` (`src/native/no_graphics.cpp`) shows a window saying that a graphics card and driver with Vulkan
are needed, and ends the program. A hidden run with no driver in reach logged that text and ended cleanly; the window itself
has not been looked at.
