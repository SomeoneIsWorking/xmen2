---
id: 305
title: openSU lists the game's mods
status: planned
created: 2026-12-31
---

openSU can install, turn, order and remove a port's mods when the port describes them (its issue 646).

- A description file in openSU's format (`sdk/port/mods.schema.json`): the folder, what a mod is, whether order counts,
  whether a change needs a restart (it does not). `sites` only when there is a page with mods the port can read.
- The key `X-OpenSU-Mods` in the desktop entry names it.
- Over the socket `mods` and `set_mods`, with the library staying the authority. The five safety points of plan 286 hold
  for whatever comes in this way too.
- Checked with openSU's `tools/port_check --mods FILE` and `--set-mods`.
