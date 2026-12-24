---
id: 250
title: The main menu shows Play Online twice without a save
status: resolved
symptom: With no saved game and no game on the network, the main menu ends in two Play Online rows
state_items: S023
tags: menu
created: 2026-12-24
updated: 2026-12-24
---

# 0250: the main menu shows Play Online twice without a save

Seen on 2026-12-24 on this PC, in every build since the seventh row of [0233](0233-play-online-is-not-in-the-main-menu-with-a-save.md).

Root cause: the menu's plan leaves the seventh row out through the game's `0x005ade70`, which clears the item's enabled
flag (`item+0x54` bit 3) and does not hide it. The row's own drawing and pointer asked only for the hidden flag.

Fix: a row that is not enabled is neither drawn nor pressed (`main_menu_row.cpp`).
