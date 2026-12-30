---
id: 299
title: The game remembers every map
status: planned
created: 2026-12-30
---

The user is not against it (2026-12-30), after a player lost their explored maps to the original's limit (issue 0297): the
game remembers the five maps visited last, and a sixth takes the place of the oldest.

- When a map's record would be replaced (`00466960`, `00466020`), the port keeps it. When a map without a record is entered,
  the port's copy is put back in place of a new one.
- The kept records belong to a game being played: a new game starts with none, and loading a save brings back the ones
  that were kept when it was written.
- They live in a file of the port's beside the save, since the save has room for one more only. The save itself stays as
  the original writes it. A save without that file, or with one that does not belong to it, plays as the original does.
- In a game with others the host's records count, as they do now.
- To read first: what a record refers to outside itself (entity numbers, the script state kept with it), and whether the
  game relies on forgetting anywhere, as for places meant to fill with enemies again.
- To show: explore six maps, go back to the first, and find it as it was left; the same after saving and loading.
