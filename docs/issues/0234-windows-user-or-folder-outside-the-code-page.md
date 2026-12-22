---
id: 234
title: the Windows game did not start when the user or a folder had a name outside the machine's code page
status: resolved
symptom: "pe_map: cannot open ...XMen2.exe: No such file or directory" for C:\Users\Łukasz
state_items: [S022]
tags: windows,paths,saves,install
created: 2026-12-22
updated: 2026-12-22
---

# 0234: names such as Łukasz on Windows

Windows gave the program its file names in the machine's own code page, where a letter the page
lacks is replaced (`Łukasz` became `Lukasz`), so the install, the saves and the package itself were
looked for in folders that do not exist.

The program now carries target-platform's UTF-8 manifest, so its names are UTF-8 as SDL and Lucent
use them. This needs Windows 10 1903 or later; older versions behave as before. The guest is not
affected: it only sees `C:\` and its save drive, and its own code page stays 1252.

Checked under Wine as a user named Łukasz, with the package, the install and the saves in folders
under that name: v0.5.4 stops at the message above, and the new build continues the save into its
level and writes `settings.dat`.
