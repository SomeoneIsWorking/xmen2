---
id: 240
title: An autosave is announced only once it is done
status: resolved
symptom: stepping onto an extraction pad shows "Autosaved" with no "Saving" before it
state_items: S015
tags: save,autosave,ui,user-report
created: 2026-12-23
updated: 2026-12-23
---

# 0240 — An autosave is announced only once it is done

Reported by the user on 2026-12-23: the word "Autosaved" appears, but nothing says beforehand that a
save is coming.

## Root cause

The checkpoint is written after 64 input polls in which the game's own save manager is idle and the
player controls a character. `AutosaveNotice` had words only for the result, so that wait was silent.

## Resolution

The notice shows "Saving..." from the first poll of the countdown until the result replaces it. A
countdown that is held up (a cutscene takes control, the game's own save screen is busy) or called
off by the main menu takes the word away again, and so does half a second without a poll, since some
cutscenes stop them. `test_autosave_policy` covers these. On the Genosha pad the word stood for the
64 frames before the write and "Autosaved" for three seconds after it.
