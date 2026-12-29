---
id: 268
title: The story's cutscenes do not play in the released builds
status: resolved
symptom: The opening films stop early and the films after each act are skipped, also from Review (0.5.27)
state_items: [S005]
tags: movie,ffmpeg,release
created: 2026-12-29
updated: 2026-12-29
---

# 0268: cutscenes stop in the released builds

Reported by three players on 2026-12-29 (GitHub issue 18 and Quiver), all on Windows. Their logs say
`SFD '…/cine01.sfd' produced no decodable video frame`.

## Cause

A release carries its own small FFmpeg, whose demuxer hands a packet of the film over whole. The port splits it into
pictures. A dark scene holds dozens of small pictures in one packet, while the player keeps 16 frames ahead: with the
frames full, the decoder refused the next picture and the player ended the film. All seven story films open dark.
Development builds use the system's FFmpeg, which splits packets itself, so they never showed it. It is not Windows:
the release's FFmpeg fails the same way on Linux.

## Fix

`fmv_sfd_give_video` and `fmv_sfd_next_video` (`src/media/fmv_sfd.cpp`) keep the unsplit rest of a packet and give one
picture at a time, only while a frame has room. `test_fmv_sfd` splits a packet of 40 pictures. With the release's
FFmpeg all 14 films decode to the end, with the frame and sample counts of the system's.

`test_fmv_decode FILM` opened its film in text mode on Windows, so it could not have shown this there; it opens it
binary now.
