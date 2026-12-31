---
id: 310
title: A save folder was empty after an update
status: investigating
symptom: after an update only settings.dat is left in the save folder in AppData
state_items: []
tags: [saves, windows, updates]
created: 2026-12-31
updated: 2026-12-31
---

Reported on GitHub (issue 19, 2026-12-31) on Windows. The player has their saves back and sent them.

## What the port does

- No version removes a save: the updater touches its own work folder and the package's files beside the program, the
  import copies only into a folder without a save and keeps what is in it, and the log's cleaning takes logs only.
- The original's own wipe of the folder (`saveloadFormat`) cannot start on PC: the state that asks for it is never given.
- The released Windows packages 0.5.17, .27, .36, .38, .40, .43, .44 and the draft of 0.5.45, started one after another
  over one AppData folder with four saves, left all four as they were (under Wine).

## What the player's files say

- Their logs of 23 December, 28 December and 30 December 19:14 UTC all found no save. A folder with only `settings.dat` is
  what the first start in a new folder makes.
- Nine of their saves carry one and the same second, 30 December 16:36:42 UTC, though they hold 2 to 28 hours of play: they
  were copied there together. The port still found none in its folder two and a half hours later, so they lay in another
  one, and came into AppData afterwards, by the import of 0.5.40 or by hand.

## The update itself, 2026-12-31

0.5.38 replaced itself with 0.5.44 from the Updates page, as a player does it, with three saves in AppData (under Wine,
`tools/update_check.py windows --live`): the saves and the settings are byte for byte the same. So the update does not remove
saves; where the player's lay before is not known.
