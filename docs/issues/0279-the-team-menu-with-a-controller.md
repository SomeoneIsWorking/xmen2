---
id: 279
title: The team menu's buttons and text are awkward
status: resolved
symptom: Details is on Y instead of A, the bottom bar's text is tiny, and Health and Energy stand far above their bars
state_items: [S008]
tags: menus,controller,text
created: 2026-12-29
updated: 2026-12-29
---

# 0279: the team menu

Reported by the user on 2026-12-29:

- On the party, A does nothing and Y opens the selected hero's details. A should open them.
- The text in the bottom bar is too small (and drawn dim).
- On the hero cards "Health" and "Energy" are too far from the bars they name, and the hero's name too far from the line under it.

`live_case.py team-pad` opens the menu, presses A on the party and takes a shot of both screens.

## Cause and fix

- The title reads only `$MENU_OTHER` for the details. On the party A now stands for it, and the bar names A while a
  controller is in use; Y still works. While a team is being chosen A still replaces a hero
  (`src/native/team_party_buttons.cpp`).
- Every menu's `$MENU_` prompts were drawn at scale 1 behind a grey mark. They are drawn 1.7 times as large, or as large
  as their box holds, in the lit colour (`src/native/footer_text.cpp`).
- The cards' text boxes stand higher than their bars; the name and level move down 5 units, Health and Energy 6
  (`src/native/hero_card_text.hpp`).
