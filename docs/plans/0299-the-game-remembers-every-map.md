---
id: 299
title: The game remembers every map
status: dropped
created: 2026-12-30
---

Taken out again on 2026-12-30, by the user's decision: a map the game has forgotten fills with enemies and loot anew, which
is how a team goes back to gain levels and gear, and with every map remembered nothing is left to fight. It was in 0.5.37 to
0.5.39. Saves made with those load as before, with the game's own five maps; the `Maps` folder beside them is no longer
read. What follows is how it was (commit 1047c6d4).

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

## Design, 2026-12-30

From the code (decomp `docs/notes/map_records.md`). One function finds a map's record for everything that asks
(`00465d80`), and one takes the place of the oldest (`00466960`).

- `src/save/kept_maps.*` holds the kept records, plain data without the game: a record's bytes with its names as text,
  since the game packs its table of names whenever a record goes. An entry that holds an item is kept without it, as the
  original gives the item back with the record.
- Before `00466960` replaces a record, that record is kept. When `00465d80` finds none and one is kept, it takes the place
  of the oldest, which is kept in turn, and its index is the answer.
- `00465f90` empties the kept ones too.
- A save is tied to its file by a digest of the bytes the game itself writes for its records, taken in `00484a60` and
  again in `00484b70`: no name of a save is needed, and a copied save finds its file. Files whose save is gone are
  removed.

## Shown on 2026-12-30, on Linux

- Three things were removed in `act3/madri/madri5`, then six more maps entered the way a portal does it (`loadZone`), then
  `madri5` again: the three were still gone and the rest was there.
- The same after saving on the game's own page, closing the game and starting it again from that save. Six kept maps took
  150 KB beside it.
- Loading a save from before shows `madri5` untouched again.

Known limits: an item left lying on the ground is gone when its map comes back from the port's own, as it was before. A
place the game fills with enemies anew only because it forgot the map stays empty now; none is known. The original's saves
from before this hold five maps, so older ones start anew once more.
