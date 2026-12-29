---
id: 266
title: Choosing which device plays for which player, during play too
status: done
created: 2026-12-26
---

# 0266: which device plays for whom

Asked for on 2026-12-26, passed on by the Borderlands 2 port's agent while the user tried its split screen: a page to
choose which device plays for which player, changeable during play, in both ports. The other port's design is its plan 0051.

- Start on a device that plays for nobody asks: go on as player one, or join as the next player.
- The keyboard or a gamepad can be moved to another player while the game runs, and a device lights up its row when it
  is used.

## What was built

The rule is Lucent's (`lucent::player_devices::Seats`, plan 0051 of the Borderlands 2 port): the first player may hold
one device of each kind and always keeps one, any other player holds one, a device put on a seat another one holds
sends that one to where it came from, and an unplugged controller keeps its player. This port's own assignment code
is gone; choices saved by earlier versions are read as before.

- **Options, Controls, Devices** lists the controllers and the four sets of keys with the player each plays for, on the
  title screen and during play. Left and right change it at once, and the row turns gold while its device is used.
- **Start** on a controller that plays for nobody, or on player one's other device, asks in the game's own question
  box: go on as player 1, join as the next player, or cancel. The level holds still meanwhile, and only that device, a
  click or a tap answers.
- The entries of every question box stand a line apart (asked for on 2026-12-26: they were too close to each other).

`live_case.py devices` drives it in the running game.
