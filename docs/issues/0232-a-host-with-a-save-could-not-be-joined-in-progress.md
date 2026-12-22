---
id: 232
title: a game in progress could not be joined when its host had a save
status: resolved
symptom: Join <host> never gets a lobby; the host's game leaves to Options and stays there
state_items: [S023]
tags: lan,multiplayer,main-menu
created: 2026-12-22
updated: 2026-12-22
---

# 0232: re-forming a game stopped in Options

The host's re-form goes to the main menu and presses Play Online, the item `label_option09`. With a
save, Continue takes a row and Play Online leaves the menu, so that item was Options. It was not
seen before because the runs that checked it had fresh profiles.

The script now has the main menu put Play Online back until it next opens
(`main_menu_offer_online`), then presses it. Checked with two copies in two networks, each with a
save: one plays, the other joins, and both load the host's level.
