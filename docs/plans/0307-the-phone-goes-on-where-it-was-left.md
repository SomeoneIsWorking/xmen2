---
id: 307
title: The phone goes on where the player left it
status: planned
created: 2026-12-31
---

The user wants every port on phones and tablets to go on where the player left it when Android has killed it in the
background, as if it had only been away (the `android` skill, last points). openSU's "Suspend game" (its `sdk/port`,
item 8) needs the same, so one owner serves both. Read from the code only; nothing is tried yet.

## What cannot be kept

The full state of the original program: its memory is tied to threads, pictures, sounds and open files of the run that
ended.

## What comes nearest

A save file of its own, never one of the player's, holding:

- what a save has: the team, levels, gear, story, and the last five maps (`map_records.md` in the decomp's notes): who is
  dead, what lies where, what is explored. The current map's record is made as if it were left;
- what a save lacks: where each hero stands, who is led, health and energy, the view;
- the version that wrote it. One that cannot be read is dropped and the game starts as usual.

Lost: a fight in progress (living enemies are at their places again), shots, effects and running powers. A
conversation or cutscene starts over or is behind. A boss fight, a timed task or a script in the middle of something goes
back to the last moment that could be kept. An online game is over.

## How

- Android tells nothing of the kill, so the file is on disk before the call that reports the leave returns
  (`SDL_EVENT_WILL_ENTER_BACKGROUND`, from an event watch). That call is on another thread than the game: it waits, for a
  limited time, until the game's thread has written the file. Where that cannot be in time, one kept in memory a little
  earlier is written. Written to a new file, then renamed.
- The next start with such a file goes straight into the level, past the menus, by the way Continue goes. Coming back to
  a game that was not killed changes nothing. Quitting from the game's own menu deletes the file.
- Then `suspend` and `resume` for openSU, with `saves().suspend` true where it can be kept.

## Order

1. Find out what a save made in the middle of a level gives, on the PC, on copies: the record of the current map, the
   heroes put back, and which level scripts take it badly.
2. The file, written and read, with a test for a damaged and an older one.
3. Android: leave with Home, `adb shell am kill` and `force-stop`, open it from the launcher; in a level, a menu, a
   conversation and a cutscene.
4. openSU.
