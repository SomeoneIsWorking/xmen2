---
id: 229
title: the first frame takes over half a minute on the Huawei tablet, and levels load slowly
status: resolved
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

The HONOR phone too, on 2026-12-24, in the first start of v0.5.18 after v0.5.14, with Start At on Continue and the folder used
in place: about a minute from the start of the process (17:27:01) to the level's autosave (17:28:03), most of it a black
screen that looked like a hang. 53 s in, the game's main thread had used only 9.6 s of processor time, so it mostly waited.

A load says so now, with a bar ([plan 256](../plans/0256-loading-bar.md)), and leaves its files and seconds in the log. On the PC the
files are opened evenly through a start: 1,390 of them in 2 s.

## Cause

With the folder used in place, every file is opened through Android's document provider, another process. On the BKY-W09 one open
takes about 14 ms and the game waits for each: a Continue start makes 1,542 opens (some 500 different files, half of them opened
again) for 16 to 21 s, and lists 277 folders for 7 to 15 s. Reading the files costs almost nothing. The provider answers several
callers at once: 160 opens take 4.7 s on one thread and 0.8 s on eight. Shaders are the smaller part: the first frame took 10.4 s
in the first start after an install and about 1 s after that.

Ruled out: opening the files directly (the app may not; they belong to no package) and reopening a descriptor through
`/proc/self/fd` (refused).

## Fix

`ReadAheadTree` (`src/native/read_ahead_tree.{h,cpp}`) stands in front of the folder. During a start or a level load it keeps every
file the game closes ready for its next open, and it records what the load opened and listed in `loads/` beside the settings. At the
next load of the same name six threads ask for those files before the game does. android-port `dc9908f` lets folders be listed side
by side.

A load without a record is served by the game's packages (`src/native/package_files.{h,cpp}`): `Packages/generated/` holds one for
each level, hero and menu, and they name 258 of the 295 files the measured level opens. When the game opens a package, the threads
ask for what it names.

Continue start on the BKY-W09 (act1/insect/insect2), 2026-12-24, from the first picture to the level: 27.4 s before, 10.7 s and
11.1 s without a record, 4.8 s and 5.7 s with one. The phone is not measured.
