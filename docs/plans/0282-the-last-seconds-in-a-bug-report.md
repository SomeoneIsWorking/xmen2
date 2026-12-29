---
id: 282
title: A bug report carries a recording of the last seconds
status: planned
created: 2026-12-29
---

# 0282: the last seconds in a bug report

Wanted by the user for all ports (relayed 2026-12-29), for a release after 0.5.29. The form is the shared one
(`bug-report` 39213cb, README "The last seconds"); Fantastic Quest 0.4.0 is the worked example.

1. Keep the last 10 to 15 seconds, small pictures and sound, with Lucent's `clip_recorder.h` on its own thread. Needs a
   Lucent of 2026-12-29 or later.
2. On opening the form pass the clip as `FormOptions::recording` and call `form.advance(seconds)` each frame.
3. On Save call `form.attachRecording(draft, rate, error)` before the commit.
4. Count what the recorder costs per frame, on the phone too, where fights already dip.
5. Look at the form with its recording in a real window: no port has yet. Trouble with the form goes to fantastic-quest.
6. Shared parts since 2026-12-30: Lucent 5083d63 has `lucent/privacy.h`, whose `anonymise(text)` every log goes through
   that leaves the machine; bug-report 4f3bc3a names on the form what goes along, and `showSaved(folder)` is called
   after Save. This port's Windows build is the first look at the cleaning on Windows paths.
