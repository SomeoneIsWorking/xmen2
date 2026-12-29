---
id: 281
title: A viewer that shows a menu without starting the game
status: planned
created: 2026-12-29
---

# 0281: menus without the game

Asked for by the user on 2026-12-29, as every look at a menu starts the game and plays into it. A tool draws a menu from
the player's own files alone: the layout (`UI/menus/<menu>.XMLB`, `tools/xmlb.py`), its scene and panels (IGB, read by
`shared/alchemy`: `igb_mesh`, `igb_raster`, `igb_object`), the port's fonts and button pictures, and sample values for
what the game fills in. A changed size or place is then seen in a second, and the game is started once at the end.

What the game places in code rather than in the layout (the words on a hero card, for example) has to be repeated in the
tool, so the last look is always the game's own.
