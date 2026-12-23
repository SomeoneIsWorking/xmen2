---
id: 247
title: Combat music clicks all the time
status: resolved
symptom: in a fight the music has a steady click, clearest with the music turned up; menu and calm music do not
state_items: []
tags: audio,music
created: 2026-12-24
updated: 2026-12-24
---

Reported on GitHub (issue 13) for v0.5.0.

Every campaign level's combat music holds two stereo tracks that play together, cut into pieces of 8192 frames that take
turns in one ADPCM stream (decomp `docs/notes/music.md`). The files were encoded as one stream, so at each piece the decoder
starts from the other track's last sample and needs up to about ten frames to arrive: a click in both tracks every 0.37 s.
The retail game has the same files and the same clicks.

`src/audio/track_join.cpp` draws those frames anew, a smooth line from the end of the track's last piece to the first right
samples, for the music files that hold two tracks (`mend_two_tracks` in `src/native/audio_adpcm.cpp`). `audio_adpcm` encodes
two tones that way and fails without it.

A recording from the game (Genosha's combat track, `SDL_AUDIODRIVER=disk`, music only) matches the file sample for sample
outside those frames and has none of the click left.
