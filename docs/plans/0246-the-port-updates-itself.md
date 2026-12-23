---
id: 246
title: The desktop port finds a new version and updates itself
status: planned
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
