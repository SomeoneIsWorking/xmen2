---
id: 266
title: Choosing which device plays for which player, during play too
status: planned
created: 2026-12-26
---

# 0266: which device plays for whom

Asked for on 2026-12-26, passed on by the Borderlands 2 port's agent while the user tried its split screen: a page to
choose which device plays for which player, changeable during play, in both ports. The other port's design is its plan 0051.

- Start on a device that plays for nobody asks: go on as player one, or join as the next player.
- The keyboard or a gamepad can be moved to another player while the game runs, and a device lights up its row when it
  is used.

## What exists

The settings assign the keyboard profiles and controllers to players one to four (`src/config/input_assignments.h`,
`src/input/`), and an assigned device joins on Start (issue 0108).

## Order

1. The rule that assigns devices to players comes from Lucent, where the Borderlands 2 port puts it. The assignment code
   here is the first input to its design; one rule stays, not two.
2. Check on the running game whether the present page can be opened and changed in play, and close what is missing.
3. Add the question on Start.
