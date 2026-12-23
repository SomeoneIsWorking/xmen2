---
id: 248
title: The team menu has no pad button for the previous hero
status: resolved
symptom: on a hero's details RT goes to the next hero and LT does nothing; the keyboard has a key for both
state_items: []
tags: input,pad,menu
created: 2026-12-24
updated: 2026-12-24
---

Reported on GitHub (issue 14) for v0.5.0.

Retail binds the menus' "previous" action to the C key only (decomp `docs/notes/menus.md`, "The team menu").
`src/native/team_hero_back.cpp` posts it for LT on the stats, gear and AI tabs. On the skills tab LT keeps its retail use,
the skill's Details. `tools/live_case.py pad-team-heroes` turns to the next hero and back.
