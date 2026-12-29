---
id: 276
title: The Back button is drawn as a "previous track" sign
status: resolved
symptom: On the Buttons page Stats Menu shows a bar and an arrow; the controller in the player's hands has two overlapping squares there
state_items: [S007, S008]
tags: input,ui,controller
created: 2026-12-29
updated: 2026-12-29
---

# 0276: the Back button's picture is not what controllers show

Seen by the user on 2026-12-29 beside an Xbox-style controller.

## Cause

The port draws the Xbox 360 signs. That controller marks Back and Start with an arrow; every Xbox controller since, and
the handhelds that follow it, mark the same two buttons with two overlapping squares (View) and three lines (Menu).

## Fix

`assets/buttons/glyphs.json` names the shared View and Menu art for the two buttons (`art`), so every prompt, the
Buttons page and the menus' help bars draw them. The buttons' places and codes are the same.
