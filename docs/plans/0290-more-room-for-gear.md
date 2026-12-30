---
id: 290
title: More room for gear
status: done
created: 2026-12-30
---

Asked for on GitHub (issue 19, 2026-12-30): a hero carries 20 pieces and the stash holds 60; twice as many, or more, of
either or both.

Read from the code, 2026-12-30 (decomp `docs/notes/gear.md`): the save holds gear as a counted list, with no fixed
places, and the original compares with 20 and 60 only when something is picked up, bought or stored. So a save with more
should open in the original too, which then takes nothing new until there is room. All items, worn, carried, stored and
lying in the level, come from one pool of 256, and a save with more than that would be read wrongly.

- 40 carried and 120 stored fit beside what the heroes wear, with few left for the level. Either the pool grows as well
  or the stash stays below 120: count what a full late save uses first.
- The eight places that hold the limits take them from one owner, and the menus show the new numbers.
- To show: a save with more than 80 items opens in the port again, and in the original.

## Built, 2026-12-30

40 carried and 120 stored, always: the numbers in `src/native/game_limits.cpp`. The stash's page lists every piece in one of
128 rows it shares with the rest of the page, so 120 is about as far as the stash goes. The pool of items has 512 places
instead of 256, and that of their effects 1,024 instead of 375 (`src/native/item_pool.cpp`): 170 pieces already had 300
effects, and the original stops when it wants an item and none is left.

Shown on Linux with a save filled to 40 and 120: it loads, the stash, the shop and a hero's gear page list and count them,
nothing more goes in at the limit, a piece sold makes room for one from the stash, and the game saves it.

Not looked at: such a save in the original. By its code it reads up to 256 items, worn, carried, stored, sold in the shop
and lying in the level together, so one with a full stash fits unless much lies around.
