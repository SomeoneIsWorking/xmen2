---
id: 222
title: The energy pack on LB, and Call Allies on LT
status: done
state_items: [S007, S008]
tags: input,controller
created: 2026-12-22
updated: 2026-12-29
---

# 0222: the shoulder buttons

On 2026-12-22 the user found the potions on R1 and L2 awkward and thought of chords with the D-pad for them. On
2026-12-29 they decided against chords for potions, as there are enough buttons: L1 and L2 change places, and L2 calls
the allies. Chords for something else stay possible.

## Design

- LB uses the energy pack, RB the health pack as before, LT calls the allies. The console had the energy pack on LT and
  no button for Call Allies. `layout_code` in `src/input/pad_binding_rows.cpp` holds the two changes; the console's own
  table stays as recovered.
- A player who had put something on LB keeps it, and the energy pack stays on LT for them.
- Menus keep LT and LB as they were: turn back, and the action before.
- The touch energy button presses LB.
