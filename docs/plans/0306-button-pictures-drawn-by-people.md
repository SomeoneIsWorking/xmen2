---
id: 306
title: Button pictures drawn by people
status: in-progress
created: 2026-12-31
---

The user wants every port to show button pictures from a freely licensed pack drawn by people, by default (the
`game-port-structure` skill, "Button pictures"). It goes out with the next release that touches the menus, with none just
for it.

## To build

- Kenney's Input Prompts (CC0) by default: the sets `kenney-xbox`, `kenney-playstation` and `kenney-keyboard` of
  `port-assets`, with `kenney-nintendo` and `kenney-steamdeck`. Pin `15b5ab9` or later.
- "Button art" in Options with "Kenney" and "Outlined". Outlined is what is there now (`gamepad-xbox360` and
  `keyboard`). It acts at once, in the menus, the prompts of the game and the Buttons page.
- The user's own copies are set to Outlined.
- Kenney is credited in the setting, the README and the licences in the packages.

## Built

- Both looks for Xbox, PlayStation, Nintendo and Steam Deck, chosen by the controller in use (plan 215's choice by family). Every
  look lies in one sheet, `prompt_atlas.png`, built from `assets/buttons/glyphs.json` by `tools/render_prompt_glyphs.py`.
- "Button Art" in Options > Controls, `input.button_art`, for all players, acting at the next frame.
- Whole keys from `kenney-keyboard` where the picture can be read at the size of a line of text: letters, digits, signs, F1 to
  F12, arrows, Esc, Tab and End. Kenney writes the longer words (Enter, Space, Backspace) small into a square; those and every
  other key have their name on the pack's wide cap.
- Kenney's licence is built into the program, and the setting names the author.
- Kenney is credited in the README.
- The controller on the Buttons page is that of the make in use, whole, with the chosen button lit: `gamepad-picture` and its
  `-playstation`, `-nintendo` and `-steamdeck` sisters in `port-assets`. Each has a sheet of its own, and only the one shown
  is loaded (`src/gpu/gpu_prompt_glyphs.cpp`).

Looked at by an agent in hidden runs on 2027-01-01, not yet by the user or a player: the pause menu, the team and hero pages, a
question box, Options and the Buttons or Keys page, with an Xbox, a PlayStation 5 and 4, a Switch Pro and a Steam Deck
controller's identity and with the keyboard. Outlined is set in the user's copy on the PC.

Left: Outlined in the user's other copies (the Ally and the tablet; the phone has no copy), two controllers of different makes at once, and the
prompts on a bright background.

## Asked for by the user (2027-01-01, PC)

The controller drawn on the Buttons page is to be that of the make in use as well: a PlayStation controller beside PlayStation
buttons, not the Xbox-shaped one with other buttons on it. Built, and out in 0.5.48.

## What it touches

- `assets/buttons/glyphs.json` names one set of 24 pad pictures; `kenney-xbox` and `kenney-playstation` have all of them
  under the same names. The places in the font stay, so each look is a second atlas with the same layout, as in
  [plan 215](0215-button-icon-styles.md). That plan's choice by controller family can come with it.
- Keys are one stretched cap with the key's name written on it, while `kenney-keyboard` has whole keys. The pack draws no
  number pad digits, minus, multiply, divide or decimal, no left and right Shift, Ctrl and Alt, no F13 and up, and no Menu
  key, and its `key_backtick` shows a tilde. Players can bind these, so they are drawn here in the pack's style and marked so.
- The white pictures are faint on a light background: look at every place they are shown.
- A second pack, `zacksly-*` (CC BY 3.0, its credit line is required), can be a further choice. It has no
  `dpad_horizontal`, `dpad_vertical` or plain stick; none of them is among our 24.
- The picture of the whole controller (`gamepad-picture`) and the touch controls are looked at too: the pack's own where
  it has one, otherwise as they are.
- Sparks of Hope is the example: its `docs/button-pictures.md`, `src/button_look.h`, `tools/draw_buttons.py`.
