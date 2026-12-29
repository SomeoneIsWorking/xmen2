---
id: 281
title: A viewer that shows a menu without starting the game
status: in-progress
created: 2026-12-29
---

# 0281: menus without the game

Asked for by the user on 2026-12-29, as every look at a menu starts the game and plays into it. A tool draws a menu from
the player's own files alone: the layout (`UI/menus/<menu>.XMLB`, `tools/xmlb.py`), its scene and panels (IGB, read by
`shared/alchemy`: `igb_mesh`, `igb_raster`, `igb_object`), the port's fonts and button pictures, and sample values for
what the game fills in. A changed size or place is then seen in a second, and the game is started once at the end.

What the game places in code rather than in the layout (the words on a hero card, for example) has to be repeated in the
tool, so the last look is always the game's own.

## Built

`uv run python tools/menu_view.py team OUT.png --mode 2` (about a second). The layout gives each item its model, its style
and the modes it belongs to; the scene (`UI/menus/<igb>.IGB`) gives its place in a flat 512x384 space and its text box's
width. `tools/menu_view/menu_scene.c` draws the models. `tools/menu_view/<menu>.json` holds what the game would write.
On the team menu the panels, hinges, bars and words lie where the game has them.

Missing: the button pictures, the scene behind the menu, the lights on the hero cards (they move by themselves), shiny
textures (drawn black), the game's own words where no sample names them, and panels the game swaps in itself (`m_invis`),
such as the details page's.
