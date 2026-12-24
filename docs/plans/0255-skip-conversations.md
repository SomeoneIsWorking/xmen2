---
id: 255
title: Skip an ordinary conversation
status: done
created: 2026-12-24
---

# 0255: skip an ordinary conversation

Asked for by the user on the HONOR phone, on a conversation of single "continue..." lines, where only cutscenes had a Skip.

- While a conversation shows a line with one response and no cutscene holds the controls, the same skip is offered: the Skip
  button on touch, Escape or Start otherwise (`src/native/cutscene_player.cpp`).
- It answers line after line through the game's own chooseResponse, with the voices suppressed
  (`src/native/conversation_skip.cpp`), so the scripts, quests and rewards behind the lines run. It stops where there is
  something to choose, where no skip is offered, and at the end.
- Not in a network game with another player, as for cutscenes.

`conversation_skip` checks where it stops; `tools/live_case.py conversation-skip` skips Cyclops' lines in the Sanctuary to his
question list by touch, an answer back to the list with Escape, and leaves by the goodbye.
