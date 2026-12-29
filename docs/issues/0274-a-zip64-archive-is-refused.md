---
id: 274
title: Setup refuses a ZIP that has a ZIP64 end record
status: resolved
symptom: A good ZIP of the game over 2 GB is refused with "archive central directory is truncated"
state_items: [S017]
tags: install,zip
created: 2026-12-29
updated: 2026-12-29
---

# 0274: a ZIP64 archive is refused

Found on 2026-12-26 with a ZIP of the whole game written by Python's zipfile, which adds ZIP64 end records above 2 GB.
Other tools add them above 4 GB or always. It may be one of the ZIPs players report as refused.

## Cause

Lucent's `entries()` (`src/zip_directory.cpp`) wants the central directory to end where the ordinary end record starts.
The ZIP64 records stand between the two. ZIP64 values themselves are not read either.

## Fix

Lucent ce746087 reads the ZIP64 end record, its locator and an entry's 64-bit sizes and offset, in the central directory
and in the local header (Lucent issue 0009, `tests/test_zip64.cpp`). The pin in `CMakeLists.txt` holds it.
