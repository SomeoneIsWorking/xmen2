---
id: 218
title: X-Men Legends II: a custom UI replacing the Dusklight-derived port settings
status: planned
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
- Replaces the RmlUi port settings menu reached from the pause menu (`src/native/options_menu.*`), drawn to sit with the retail UI.
- A fresh design that fits this game's look (its fonts, colours, frames and layout), not copied
  from Dusklight or another project.
- Behaviour and data (settings, bindings, rows) stay with their owners; only how they are
  presented is replaced.
- Generic art (button prompts, device icons) still comes from `port-assets`.
- Shown as frames from the running game, one option at a time; after two rejected options, a
  numbered sheet of choices.

## Done when

The game shows its new menu in the running product and the old layout is gone from what players
see.
