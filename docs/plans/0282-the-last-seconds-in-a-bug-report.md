---
id: 282
title: A bug report carries a recording of the last seconds
status: in-progress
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

## Built, 2026-12-30

- `src/gpu/gpu_clip.cpp` takes the scene at 480x270 fifteen times a second in a command buffer of its own and collects it
  in a later frame, so no frame waits; `src/diagnostics/last_seconds.cpp` keeps it with the mixed sound through Lucent's
  recorder. Computers only: a report is asked for with a key, which a phone does not have.
- The form plays the recording, can leave it out, and after Save says where the report lies, with a button that opens the
  folder. The log and the settings go through `lucent::privacy::anonymise`.
- The form shows its screenshot again. Since the port's UI files were built in (issue 224) it could not read the picture,
  though the report had it.
- Seen in the hidden game, with a silent sound driver: 15 seconds, 225 pictures and sound, 5 MB; no user name in the log,
  the settings or the report.
- Cost here: 0.5% of the frame thread's samples, and 25 ms a second on the recorder's own thread.
- The Windows build, under Wine: the form shows the screenshot and the recording, the report is saved under
  `AppData\Roaming\xmen2\bug-reports`, and the log writes the home folder as `~`, without the user's name.
- The report's command names only what is in the report: without a save it starts the game at its title.

## Left

- The Windows build on a real Windows computer.
- "Open the folder" was not pressed: the run was hidden, and it opens a window of the system.
- What the recording costs on the Ally.
