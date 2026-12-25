---
id: I073
kind: instrument
status: trusted
created: 2026-08-30
---

## Instrument

tools/appimage_setup_probe.py -- packaged setup dialog/persistence probe

## Validated by

The public v0.1.1 artifact, known to load project .env before --appimage parsing, failed because no Browse selection was persisted; the rebuilt artifact passed prompt, file-selection, and isolated install-path persistence through the same probe.

On 2026-12-25 it was rewritten for the setup screen (plan 0263): Return in the setup window, the stand-in file window,
and a second start with no file window, which walks the screen's own list to the game. It also takes a built `x2native`.

## Known failure modes

(none recorded yet)
