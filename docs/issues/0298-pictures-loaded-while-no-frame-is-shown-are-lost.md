---
id: 298
title: Pictures loaded while no frame is shown are lost
status: resolved
symptom: after a level loads with the window minimised, textures have wrong or missing blocks until they are loaded again
state_items: [S003]
tags: [rendering, textures, windows]
created: 2026-12-30
updated: 2026-12-30
---

Found in the logs a player on Windows attached to GitHub issue 22 (24 and 28 December). In two of the nine runs no frame
could be opened for up to 25 seconds, as when the window is minimised, while a level loaded: "this frame's uploads
exceeded 8 staging page(s)", 6810 and 13465 times.

What goes to the graphics card waits in a ring of 32 MB (`gpu_staging_ring`), which was emptied only by a shown frame.
Past that every upload was refused and never repeated, so the texture kept whatever its memory held.

Now the ring is submitted when it is full (`gpu_upload_batch_stage`). It may explain issues 0287 and 0270; the runs in
the logs do not say which textures were lost.

Shown by the graphics self-test: 78 MB of uploads with no frame between them, none lost (`--vk-selftest`, "uploads without
frames"). Not seen with a real minimised window.
