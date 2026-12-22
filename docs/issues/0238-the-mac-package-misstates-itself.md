---
id: 238
title: the macOS package states the wrong version, system and identifier, and a hidden start shows a window
status: resolved
symptom: v0.5.6 says it is 0.1.4 and runs on macOS 13; the first-open advice does not work since macOS 15; --no-window opens the setup screen
state_items: [S014]
tags: macos,packaging,setup
created: 2026-12-23
updated: 2026-12-23
---

# 0238: five faults of the macOS package

Found by starting v0.5.6 on an M2 Mac with macOS 26.7.3, which has no game files.

- **Version.** `Info.plist` held a fixed 0.1.4. It is the release the source is at now.
- **System.** It stated macOS 13, but the program and the Homebrew libraries packed with it are built
  for 15.0, the system of the machine that packages it. The app and the README state 15 now, and
  packaging refuses a bundled file that needs a newer one. Running on 13 would need every one of
  those libraries built from source for it.
- **Identifier.** It is `com.someoneisworking.xmen2`, as on Android. Settings and saves are not kept
  under it. macOS keeps folder permissions by it, so it may ask for those once more.
- **First open.** Right-click > Open does not get past the block since macOS 15. The README and the
  release notes name System Settings > Privacy & Security > Open Anyway.
- **Hidden start.** With no game chosen, `--no-window` opened the setup screen. It exits with 3 and
  says why.

The first four are to be seen on a Mac with the next release.
