---
id: 218
title: X-Men Legends II: a custom UI replacing the Dusklight-derived port settings
status: in-progress
created: 2026-12-21
---

# X-Men Legends II: a custom UI replacing the Dusklight-derived port settings

Asked for 2026-12-21 (Fedora PC): the game ports' UIs are poor. Their menus were modelled on
Dusklight's RmlUi layout; Dusklight's own UI is good, but the copies came out badly. Every game
gets a new custom UI instead. The same request covers the PSX titles (psxport plan 0237),
X-Men Legends II, Little Fighter 2 and zelda3d-revamped.

## Design

- The toolkit is not the problem: RmlUi can stay where it is used. What each game needs is a
  menu tailored to it and properly organized: settings grouped into submenus that open into their
  own pages, rather than long flat rows on a few tabs.
- Replaces the port settings in the game's Options (`src/native/options_menu.*`). They had left
  RmlUi in v0.4.1 (plan 203) for a flat column of cards beside the retail panel and two pages of
  their own, Controls and Key Bindings; those are what this replaces.
- A fresh design that fits this game's look (its fonts, colours, frames and layout), not copied
  from Dusklight or another project.
- Behaviour and data (settings, bindings, rows) stay with their owners; only how they are
  presented is replaced.
- Generic art (button prompts, device icons) still comes from `port-assets`.
- Shown as frames from the running game, one option at a time; after two rejected options, a
  numbered sheet of choices.

## The design

One Options screen everywhere. The left rail holds the topics as the PDA's cards: Audio, Video,
Camera, HUD, Controls and Gameplay. One panel in the game's own frame shows the topic's page, named
by the way to it ("Controls > Player 1 > Keys"), with a line of help at its foot. Controls lists the
four players; a player's page has the keyboard and controller they hold and leads to their Keys and
their Buttons, grouped as Move, Fight, Team, Camera, Quick Powers and Game. Buttons draws the
controller beside the rows and lights the button of the row in focus. Back goes up one page.

## Progress

- Shown in the running game 2026-12-22 (Fedora PC): at 1600x900, 800x600 and a phone's 2728x1264,
  from the main menu and in a level, by mouse, keyboard, virtual controller and touch
  (`tools/live_case.py options-rows`, `options-pages`, `touch-menu`, `touch-pda`, `menu-model`,
  `options-back`, `native-resolution`).
- The column, the two extra menus and touch's own Options page are deleted.
- Open: the user's word on the look, and a run on a real controller and a real touchscreen.

## Done when

The game shows its new menu in the running product and the old layout is gone from what players
see.
