---
id: 311
title: A quicker cold start
status: planned
created: 2026-12-31
---

On the user's phone a game that was killed goes on (plan 0307) much sooner than a cold start brings up the menu, and the
user wonders whether a cold start can be as quick.

## What a cold start does that going on does not

Going on puts the started game's memory back. A cold start runs the game's own start: its libraries and engine, the
first packages and fonts, the sounds, the intro films, the main menu, and then, for Continue, a level.

## Design

1. Measure one cold start on the Ally and one on the phone, split by those steps, from the log's own times.
2. Make the longest steps shorter themselves: work done twice, files and pictures read one after another that could be
   read side by side, waits that wait for nothing.

Decided against by the user, 2026-12-31: keeping a started game's memory from the first start and beginning every later
one from it.
