---
id: 241
title: Options' topic names touch the left side of their cards
status: resolved
symptom: Audio, Video and the other topic names start on the card's frame
state_items: []
tags: ui,options
created: 2026-12-23
updated: 2026-12-23
---

Reported on 2026-12-23. The names were inset by half a letter from the card's box, which is as wide as the frame's left
side. `write` in `src/native/options_screen.cpp` insets them by 1.2 letters (`kTopicPad`).
