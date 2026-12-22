---
id: 225
title: No sound after coming back from another app
status: resolved
symptom: After switching to another app and back the game plays on in silence
state_items: S005, S018
tags: audio,android
created: 2026-12-22
updated: 2026-12-22
---

# 0225 — No sound after coming back from another app

Reported by the user on their Honor phone (v0.5.0, 2026-12-22). On the tablet the same build got its sound back
after 25 s away, so the loss depends on the device or on what the other app does.

SDL's AAudio driver pauses its stream when the app leaves and starts the same stream when it returns. Android
can end a stream in between. SDL replaces an ended stream only from its playing step, which waits for that
stream to ask for more sound, so an ended stream can stay silent for the rest of the run. That this is what the
phone did is read from SDL's source, not observed.

Fixed in `src/native/dsound_mixer.cpp`: coming back to the app (`SDL_EVENT_DID_ENTER_FOREGROUND`) closes the
device and plays through a newly opened one. SDL hands that event to event watchers and never queues it, so
v0.5.1, which looked for it in the queue, did nothing on Android; the tablet showed that. `GET /ui/foreground`
sends the event, and
`tools/live_case.py touch-cluster` checks that the mixer keeps being asked for sound afterwards. The log line
`DSOUND: playback device opened again` marks each return. On the tablet each return now opens a new AAudio player that keeps asking for sound. The phone has not been tried yet.
