# Ideas

Maybes, not yet asked for as work. A plan goes in `docs/plans/` once one is chosen.

- Cutscene skip in a network game: the host decides the skip and sends it to
  every machine for one tick, so each completes the sequence on the same tick
  (xmen2-decomp docs/notes/cutscene_player.md, Network sessions; #209).
- 2026-12-31: suspend the game from openSU and go on at the same place later (its `sdk/port`, item 8). A save holds the
  team, the story and a record of the last five maps, made when a map is left (xmen2-decomp docs/notes/map_records.md).
  So: record the current map, save into a file of its own, and add where each hero stands, health and energy. Not
  offered in conversations, cutscenes, boss fights or online. Open: whether level scripts survive it.
