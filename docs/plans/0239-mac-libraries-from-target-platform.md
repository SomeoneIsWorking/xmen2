---
id: 239
title: the Mac app takes its libraries from target-platform and runs on macOS 13.3
status: planned
created: 2026-12-23
---

# 0239: an older macOS through shared libraries

## Why

The app states macOS 15 (issue 0238) because the Homebrew libraries packed with it are built for the
system of the machine that packages it. The shared target-platform repository builds Mac libraries
that run from 13.3, and more are being added there for another port.

## Order

1. When those have landed, check that they cover what the app carries: SDL3, SDL3_image, FFmpeg,
   FreeType, the Vulkan loader and MoltenVK, and what these link. One that is missing is asked for
   there; nothing is built for this port alone.
2. Compare each version with the one in use now, SDL's fork commits above all.
3. Build and package against them, with 13.3 as the deployment target of the program too. Set
   `MINIMUM_MACOS` in `tools/package_macos.py`, the README and the release notes; packaging refuses a
   file that needs a newer system.
4. Have the ZIP started on a Mac before the README says 13.3.

The Windows libraries can come from the same repository; that is a separate change.
