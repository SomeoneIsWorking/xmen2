---
id: 306
title: Button pictures drawn by people
status: planned
created: 2026-12-31
---

The user wants every port to show button pictures from a freely licensed pack drawn by people, by default (the
`game-port-structure` skill, "Button pictures"). It goes out with the next release that touches the menus, with none just
for it.

## To build

- Kenney's Input Prompts (CC0) by default: the sets `kenney-xbox`, `kenney-playstation` and `kenney-keyboard` of
  `port-assets`, there since `c395965`.
- "Button art" in Options with "Kenney" and "Outlined". Outlined is what is there now (`gamepad-xbox360` and
  `keyboard`). It acts at once, in the menus, the prompts of the game and the Buttons page.
- The user's own copies are set to Outlined.
- Kenney is credited in the setting, the README and the licences in the packages.

## What it touches

- `assets/buttons/glyphs.json` names one set of 24 pad pictures; `kenney-xbox` and `kenney-playstation` have all of them
  under the same names. The places in the font stay, so each look is a second atlas with the same layout, as in
  [plan 215](0215-button-icon-styles.md). That plan's choice by controller family can come with it.
- Keys are one stretched cap with the key's name written on it, while `kenney-keyboard` has whole keys and only some of
  them: no F1 to F12, Delete, Home or digits of the number pad. Look for those in the same pack first.
- The picture of the whole controller (`gamepad-picture`) and the touch controls are looked at too: the pack's own where
  it has one, otherwise as they are.
- Sparks of Hope is the example: its `docs/button-pictures.md`, `src/button_look.h`, `tools/draw_buttons.py`.
