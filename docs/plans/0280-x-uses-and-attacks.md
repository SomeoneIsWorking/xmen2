---
id: 280
title: X uses what is in reach and attacks otherwise
status: in-progress
created: 2026-12-29
---

# 0280: X uses, else attacks

Asked for by the user on 2026-12-29: X on a controller is Use as before, and also an attack. The two share the button and
Use comes first: X attacks only when there is nothing in reach to use. A stays the attack as well.

## Built

`src/native/use_button_attack.cpp`. A hero that can grab still grabs an enemy in reach, and an object that can be lifted is
lifted. Where the title finds nothing, X starts the hero's first attack, and in a combination it counts as Attack. A thing
too heavy says so and is then hit. X with the right trigger stays a power; keyboard, touch and flying heroes are unchanged.

Seen: X beside nothing, in a combination, at a rock too heavy, with the right trigger. Not seen: at a door or switch, at an
enemy, with a hero who grabs.
