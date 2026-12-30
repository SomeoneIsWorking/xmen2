---
id: 300
title: Saves of the original game are not found
status: resolved
symptom: on Windows, Load Game says there is no save data, although the player has saves of the original game
state_items: []
tags: [saves, windows]
created: 2026-12-30
updated: 2026-12-30
---

Reported on GitHub (issues 19 and 22, 2026-12-30) as 0.5.38 not being able to read the player's saves. It refused none: their
logs of 23, 28 and 30 December all show "No X-men Legends 2 save data present on hard disk", and the save folder they sent holds only
`settings.dat`. A save from an older version loads in 0.5.38 on Linux and in its Windows package, and stays as it is.

## Cause

The port keeps its saves in its own folder, and never looked where the original keeps them: `Activision\X-Men Legends 2\Save` in
the user's Documents. That theirs lie there is an inference, not yet confirmed by the player.

## Fix

On Windows a save folder without a save begins with a copy of the original's (`user_data_follow_launcher`). The original's
files are only read, and a folder that has a save is left alone.
