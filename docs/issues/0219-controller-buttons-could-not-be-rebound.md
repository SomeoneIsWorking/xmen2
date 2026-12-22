---
id: 219
title: controller buttons could not be rebound, triggers seem dead and Call Allies had no button
status: resolved
symptom: "Windows, v0.4.2: no way to rebind a controller; the analog triggers do nothing; no controller button calls allies"
state_items: S006, S007, S008
tags: input,controller,triggers,bindings,allies
created: 2026-12-22
updated: 2026-12-22
---

# 0219 — controller rebinding, triggers and Call Allies

GitHub issue #13 (2026-12-21, Windows). Its audio clicks are not part of this record.

## Rebinding and Call Allies: fixed

The controller always used the console layout, which leaves the PC's Call Allies
action without a button. Options > Controls > Player > Buttons (plan #218) now
binds every action without a direction, Call Allies included; it starts unbound, as every button is
taken by the console layout.

## Triggers: fixed

Two causes, both in how the game reads an Xbox pad through DirectInput:

- A binding that is not a stick counts as pressed past 0.75 of its travel
  (`0x00682c10`), so a light pull did nothing.
- Both triggers are the two ends of one axis (codes 5 and 6), so holding both
  read as neither. The Xbox release had them as two buttons (C225).

The pad now also presents each trigger as a button after the ten a 360 pad has
(DirectInput buttons 11 and 12, codes `0x1f` and `0x20`), pressed past 0.3 and
let go below 0.2, and the bindings use those. The shared axis stays as it was.

In a level with a synthetic pad, a 0.35 pull opens the power wheel, and so does
RT with LT held. Not run on a physical controller.
