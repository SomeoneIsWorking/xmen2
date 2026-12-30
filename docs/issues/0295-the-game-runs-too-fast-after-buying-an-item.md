---
id: 295
title: The game runs too fast after buying an item
status: open
symptom: after buying an item in the X-Mansion the game suddenly runs in fast motion
state_items: []
tags: [timing, shop]
created: 2026-12-30
updated: 2026-12-31
---

Reported on GitHub (issue 22, 2026-12-30) by a player on Windows, version not said, with a clip that has not been
opened. The player also runs a
trainer, a program that changes the game's memory, which could do this by itself.

Not reproduced (2026-12-31, Linux). In `act4/mansion/mansion1` the game's own clock (`+0x3e8` of the object at
`0x00729960`) runs 1.000 game seconds a second before a bonus skill point is bought in the shop, after it, and after the
shop is left. The one script of the game that changes its speed is a cutscene's (`egypt5/monolith_intro.py`), and it
only slows it. Left open for word on whether it happens without the trainer.
