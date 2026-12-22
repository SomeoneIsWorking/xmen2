---
id: 224
title: Touch buttons lost their style and art
status: resolved
symptom: In a level the stick and attack buttons are missing and the power icons stand in a row at the top left
state_items: S020, S018
tags: touch,ui,android
created: 2026-12-22
updated: 2026-12-22
---

# 0224 — Touch buttons lost their style and art

Seen by the user on their Honor phone (v0.5.0, 2026-12-22): only the three power icons drew, as an unstyled
row over the vitals. The power icons come from the game's own files; everything missing came from the port's
`ui` folder, so the page had been built without its stylesheet and button art.

The folder was copied out of the APK at launch and read when the overlay first drew. Why those reads failed on
the phone was not established. The same v0.5.0 build was not seen doing it on the tablet.

Fixed by removing the folder: the stylesheet, icons, fonts and controller picture are compiled into the program
(`X2_UI_FILES` in `CMakeLists.txt`, `tools/embed_ui_resources.py`, `src/ui/ui_resources.h`). RmlUi reads them
through `src/ui/ui_resource_files.cpp`. No package carries a `ui` folder any more, and the port asking for a file
that was not built in is fatal at once. `tools/live_case.py touch-cluster` draws the buttons from a build with none.
