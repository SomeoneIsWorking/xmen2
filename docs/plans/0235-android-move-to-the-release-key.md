---
id: 235
title: a phone with a debug-signed copy moves to the release key and keeps its saves
status: planned
state_items: [S018]
created: 2026-12-22
---

# 0235: from the debug key to the release key on Android

## Why

The HONOR phone's copy was first installed from a debug build, so Android accepts updates for it only
with this PC's debug key. The published APK carries the release key: the phone cannot install it
over that copy, and every version needs `tools/android_update_device.py`, which signs the release
again for that phone. Changing the key means removing the app once.

## What an uninstall removes

- **Kept:** `Documents/X-Men Legends 2` in shared storage, with the game (`game/`) and the saves,
  settings and key bindings (`saves/`). Read on the phone on 2026-12-22: every save of that day's
  backup is there, and a newer autosave.
- **Removed:** the app's private files. These are run logs, input recordings, the debug settings file
  and an older copy of the saves from before the shared folder. The app also loses its access to the
  folder; **Use existing install folder** in the setup gives it back, with no import.

## Order

1. In the Android emulator: a debug-signed copy with a folder and saves, uninstall, install the
   published APK, choose the existing folder, continue a save.
2. On the phone, with the game closed: copy `saves/` to this PC and compare every file.
3. **Ask the user before removing the old copy.**
4. Uninstall, install the published APK, and let the user choose the folder and continue a save.

## Progress

- `tools/android_update_device.py` updates the phone in the meantime. Its check matched the phone's
  certificate and refused the version already installed there.
