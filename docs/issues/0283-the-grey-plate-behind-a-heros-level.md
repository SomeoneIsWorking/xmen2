---
id: 283
title: The grey plate behind a hero's level looks wrong
status: investigating
symptom: On the team menu's hero cards the level number stands on a flat grey plate that does not match the card
state_items: [S008]
tags: menus,rendering
created: 2026-12-29
updated: 2026-12-29
---

# 0283: the grey plate behind the level

Reported by the user on 2026-12-29 from a shot of the team menu (v0.5.29). The slanted plate behind the level is plain
grey; the experience bar on the details page has the same grey.

It is the game's own look. The plate is a mesh of its own in `ui/models/m_team_namebar` whose four corners are stored as
opaque (60, 60, 60), and the shot shows exactly that. The empty part of a bar is (64, 64, 64) in `m_team_healthgauge`,
and exact on screen too.

Open: whether the port gives the plate another colour, for example the card's own brown. The user decides.
