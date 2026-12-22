---
id: 229
title: the first frame takes over half a minute on the Huawei tablet, and levels load slowly
status: open
symptom: long wait before the first frame and at every level load on the BKY-W09 tablet
state_items: [S010, S018]
tags: android,tablet,performance,loading,saf
created: 2026-12-22
updated: 2026-12-22
---

# 0229: slow start and level loads on the tablet

Seen on the BKY-W09 on 2026-12-22 with the game folder used in place: the first frame came after
35.8 s with the v0.5.2 code and 39.4 s with v0.5.0, and a level took about 45 to 75 s to load. It
is not a regression.

Not investigated yet. Each file open goes through the folder grant when the install is used in
place, so the split between file opens, reads and guest code is the first thing to measure.
