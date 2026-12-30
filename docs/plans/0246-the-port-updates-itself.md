---
id: 246
title: The desktop port finds a new version and updates itself
status: in-progress
created: 2026-12-23
---

Asked for on 2026-12-23 for every port: look for a new version, and be able to install it.

- The shared `self-update` module does the work; Benefactor is the model.
- In Options, in the game's look: a quiet line when there is a new version, what is new in it, the update itself, and an
  on/off for the automatic check. Nothing during play.
- Desktop only for now. Goes into the release after v0.5.10.
- Updates are signed on the PC at release time (the `release` skill). Shown working when an installed copy has updated
  itself from the public release page.
- The Windows package then imports `winhttp.dll`. target-platform's import audit allows it from `1d77f23`; a kept
  `build/deps/target-platform` has to move with the pin.
- The release workflow has to attest its packages, or `release_signing.py sign` refuses them.

## Progress

- 2026-12-24: Options has the Updates page, and the main menu says when a new version is out. `tools/update_check.py`
  built two versions with a test key and had the older finished package replace itself from its own menu, on Linux and
  for Windows under Wine: the newer one ran in its place, the version before was removed and the settings were kept.
  The Linux check found that the AppImage's own `--appimage` was handed to the new AppImage, which refused it.
- The release workflow names the version and attests its packages; `tools/release_finish.py` signs and publishes.
- v0.5.12, the first release with the updater, updated itself to v0.5.13 from the public page, on Linux and for Windows
  under Wine: the new version ran in its place, the one before was removed and the settings were kept. The first try met
  GitHub's limit of 60 unnamed requests an hour, which the page said; `release_finish.py` waits for it now.
- 2026-12-30: on a Mac, 0.5.30 updated itself to the public 0.5.32: it restarted as the new version, the one before was
  removed, the settings were kept and the signature is valid.
- Left: on a Mac, a copy downloaded with a browser (whether macOS asks about the developer after the swap).
