---
id: 308
title: A line runs through the rows of the Options pages
status: resolved
symptom: a thin orange line crosses the option rows behind their text, on some rows or on all of them
state_items: [S008]
tags: [options, menus]
created: 2026-12-31
updated: 2026-12-31
---

Reported on GitHub (issue 20) in v0.5.43 at 1920x1080 with 8x anti-aliasing.

A row's plate was the game's hero panel (`m_pda_players_panel`) pressed to the height of a row. The panel has a divider
across its middle, two units of its 229 high. In a row that is under half a pixel: without anti-aliasing it was seen on
the rows where it met a pixel, with it on every row, faintly.

The plate is now `m_svs_list_panel`, the same frame without a divider. Seen at 1920x1080 with 8x anti-aliasing.
