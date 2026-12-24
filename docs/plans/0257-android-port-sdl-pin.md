---
id: 257
title: Move the Android layer and the setup screen to their newest pins
status: done
created: 2026-12-24
---

# 0257: newer pins for android-port and setup-ui

`bootstrap.py` pinned android-port `9b48caa` and setup-ui `f6d3e6d`. Newer ones hold fixes for coming back to the app:

- android-port `ecbe405`: SDL no longer crashes in its Vulkan 2D renderer when the app returns after its surface vanished, and
  (`15fcd08`) an audio stream lost in the background is built again on return. The shared native prefix is already built for it,
  so the next Android build here needs this pin.
- setup-ui `89ae27a`: the setup screen makes its textures again after the renderer was reset.

The game itself does not draw with SDL's 2D renderer; the setup screen does.

No Android release goes out on the new pin until leaving and returning in a running game has passed on a device: picture, sound
and touch are back. Starting the game on the phone needs the user's word.

Now pinned: android-port `dc9908f` (also folders listed side by side, [issue 229](../issues/0229-slow-first-start-and-level-loads-on-the-tablet.md)) and setup-ui `89ae27a`.
On the BKY-W09, 2026-12-24: twice out of a running level to the launcher for 20 s and back, in the same process. The picture was
there, the audio stream was playing again, and a finger on the stick walked the hero.

The framework's Java comes from the pinned checkout (`X2_ANDROID_FRAMEWORK_JAVA_DIR`); android-port no longer copies it into the
native prefix.
