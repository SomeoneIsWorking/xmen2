---
id: 226
title: Letters of a word stood on different lines
status: resolved
symptom: In "Start At" on Options > Gameplay the S sits higher than the letters after it
state_items: S025
tags: text,menu
created: 2026-12-22
updated: 2026-12-22
---

# 0226 — Letters of a word stood on different lines

Seen by the user on their Honor phone (v0.5.0, 2026-12-22). `OutlinePen::add` placed each outline letter on its
own retail glyph's baseline. Retail places a capital and a small capital by boxes of different heights, which
can land on different pixel rows.

Fixed: every letter of a run stands on the run's first baseline (`src/native/outline_text.cpp`,
`tests/test_outline_text.cpp`).
