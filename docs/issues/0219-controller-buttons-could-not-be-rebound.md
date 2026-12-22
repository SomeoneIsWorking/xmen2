---
id: 219
title: controller buttons could not be rebound, triggers seem dead and Call Allies had no button
status: investigating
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
binds any action, Call Allies included; it starts unbound, as every button is
taken by the console layout.

## Triggers: open

- Both triggers are the two ends of one DirectInput axis (codes 5 and 6), as the
  retail game reads an Xbox pad on Windows. Holding both reads as neither.
- One trigger at a time reaches the game from a synthetic pad (C222, C224), so
  the report needs the controller it was seen on, or its run log.
