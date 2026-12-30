---
id: 288
title: The party falls behind in Act 3
status: resolved
symptom: In Act 3 the other heroes stop or walk another way and do not follow the hero being played
state_items: [S003]
tags: [ai, gameplay]
created: 2026-12-30
updated: 2026-12-30
---

GitHub issue 21, 2026-12-30, Windows, with four clips. In them a blue stone building with pillars and doorways: the hero
played walks on while the others stand at the wall behind, one goes on ahead alone, and in one a room is seen with nobody
in it. Party level 31 to 33.

The clips are the Temple of Madri; the longest is `act3/madri/madri5`, at the end of its middle corridor. The floor
there drops 360 units into the hall, and the level's walking map (`madri5.NAVB`) has no cells between the corridor
(y up to cell 90) and the hall (from cell 98), nor a link.

Shown in the game, 2026-12-30, with the party below and the hero played above: the three walk to the wall under the
drop and stand there for as long as the hero stands still, as in the clip. When the hero walks on, the game places the
three next to the hero, one by one, within about eight seconds. Downwards it is the same: they wait at the edge until the hero in
the hall takes some steps.

The port replaces none of the code that follows (0x0050b7c0, 0x0050c210, 0x00503b90, the trail 0x005045e0) or finds the
way (0x00490000 to 0x00495300), so the original should do the same; it was not run to compare. Only heroes who fly are
sent after a hero more than 84 units higher or 200 away (0x0050b7c0).

Ruled out: maps larger than the game's grid (252 cells a side, 200 blocks of 9x9; the largest needs 175), and frame rate
(the clips run at 60). The rest of madri5 was walked with a full party: they fell behind up to about 1000 units and
caught up by themselves.

The rule that places them is 0x00504720 (decomp `docs/notes/party_follow.md`): a hero who is behind and off the screen
is put on the newest spot of the leader's trail that the player cannot see. While the leader stands still every spot
near them is in view, so nobody is placed.

The fix, wanted by the user on 2026-12-30 though the original does the same: a hero for whom that finds nothing, and who
has not got 40 units away in three seconds, takes a place in the leader's formation, or else the nearest free cell round
the leader at the same height, by the game's own placing, which refuses a taken spot (`src/native/party_catch_up.cpp`).
On the leader's own floor they are set down on it; elsewhere they hang slightly above until they move, as the game's
placing leaves them.

Shown in `act3/madri/madri5` with the hero standing still: before, the three stayed behind; now all three are beside the
hero within three to nine seconds, up at the chests over the drop, down in the hall and from the other side of the
level, and follow again when the hero walks. The heroes were moved there by script, not played there. The shorter
clips' other places were not tried.
