---
id: 283
title: The grey plate behind a hero's level looks wrong
status: open
symptom: On the team menu's hero cards the level number stands on a flat grey plate that does not match the card
state_items: [S008]
tags: menus,rendering
created: 2026-12-29
updated: 2026-12-29
---

# 0283: the grey plate behind the level

Reported by the user on 2026-12-29 from a shot of the team menu (v0.5.29). The slanted plate behind the level is plain
grey; the experience bar on the details page has the same grey.

First step: which draw it is and the colour the game gives it (`ui/models/m_team_namebar`, or a bar the card draws
itself), to tell the game's own look from a fault of the port.
