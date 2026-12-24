---
id: 229
title: the first frame takes over half a minute on the Huawei tablet, and levels load slowly
status: open
symptom: long wait before the first frame and at every level load on the BKY-W09 tablet
state_items: [S010, S018]
tags: android,tablet,performance,loading,saf
created: 2026-12-22
updated: 2026-12-24
---

# 0229: slow start and level loads on the tablet

Seen on the BKY-W09 on 2026-12-22 with the game folder used in place: the first frame came after
35.8 s with the v0.5.2 code and 39.4 s with v0.5.0, and a level took about 45 to 75 s to load. It
is not a regression.

Not investigated yet. Each file open goes through the folder grant when the install is used in
place, so the split between file opens, reads and guest code is the first thing to measure.

The HONOR phone too, on 2026-12-24, in the first start of v0.5.18 after v0.5.14, with Start At on Continue and the folder used
in place: about a minute from the start of the process (17:27:01) to the level's autosave (17:28:03), most of it a black
screen that looked like a hang. 53 s in, the game's main thread had used only 9.6 s of processor time, so it mostly waited.
What it waited for is not measured: file opens through the folder grant, or the graphics driver building the shaders anew
after an update. A second start of the same version tells the two apart.

A load says so now, with a bar ([plan 256](../plans/0256-loading-bar.md)), and leaves its files and seconds in the log. On the PC the
files are opened evenly through a start: 1,390 of them in 2 s.
