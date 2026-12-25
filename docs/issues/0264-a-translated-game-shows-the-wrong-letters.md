---
id: 264
title: A translated game shows Western letters in place of its own
status: investigating
symptom: With a Russian translation the menus read as accented Latin letters (GitHub issue 16)
state_items:
tags: text,fonts
created: 2026-12-25
updated: 2026-12-25
---

# 0264: a translated game shows the wrong letters

Reported on GitHub on 2026-12-25 with a screenshot from an Android phone: the main menu in Russian, each word drawn
as the Latin-1 reading of its Windows-1251 bytes.

## Cause

A translation draws its letters into the game's font textures, under the codes of the accented Latin letters. The
port's sharp text replaced every letter of a known font with its own Latin typeface, whatever the texture held.

## Fix

Only a font whose texture is the original one gets sharp text (`src/native/original_fonts.cpp`, by CRC32). A changed
font is drawn with its own letters. `tools/live_case.py translated-fonts` starts the game with two changed fonts.

## Left

- The reporter's own files have not been seen; they confirm it with the next release.
- Sharp text for Cyrillic would need a typeface that has it; Barlow has none.
