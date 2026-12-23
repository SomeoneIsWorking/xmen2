---
id: 245
title: The sound crackles in busy fights
status: resolved
symptom: with effects at full volume, many powers and hits at once sound harsh and crackling
state_items: []
tags: audio,mixer
created: 2026-12-23
updated: 2026-12-23
---

`dsound_mixer.cpp` added every playing buffer and cut the sum off at full scale. Recordings of three fights had 6.6 to 9.1%
of their samples cut off that way.

`src/audio/mix_limiter.cpp` now turns the whole mix down at once while it is too loud, holds that for 25 ms and lets it come
back over about 150 ms. A mix within full scale passes unchanged. `mix_limiter` checks the shape of a loud tone, an
untouched quiet one and the way back.
