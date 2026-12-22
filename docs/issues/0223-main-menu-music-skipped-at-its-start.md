---
id: 223
title: Main menu music skipped at its start
status: resolved
symptom: The main menu music starts, then jumps ahead a few times before it plays on normally
state_items: S005
tags: audio,music,menu
created: 2026-12-22
updated: 2026-12-22
---

# 0223 — Main menu music skipped at its start

Heard by the user on earlier builds, and described the same way on GitHub issue #13. On 2026-12-22 the
user found it fine on the HONOR phone, which holds v0.5.0. No change is known to be the one that
fixed it and the cause was never shown, so this is closed on the user's ear alone.

## Where to look if it comes back

Read from the game's code, not observed: a music stream is a looping buffer of 580,608 bytes or more.
`0x00596050` creates it with one 32 KB piece in it, and `0x00595d60`, once per audio service tick
(`0x0058f9f3`), adds at most one more piece, when the play cursor is at least 32 KB away from the
write position. The first piece lasts a fraction of a second, so one long frame just after the music
starts lets the play cursor pass the write position; the game does not notice, and the buffer then
plays what is not written yet. Compare the play cursor with each `Lock` offset of that buffer in
`dsound.cpp` during a menu boot.
