---
id: 217
title: setup requires msdia80.dll, which the game never uses
status: resolved
symptom: "a disc install without msdia80.dll is refused: Install is incomplete: missing msdia80.dll beside XMen2.exe"
state_items:
tags: install,loader,setup
created: 2026-12-15
updated: 2026-12-15
---

# 0217 — setup requires msdia80.dll, which the game never uses

## Observed

GitHub issue #8: a disc install had no `msdia80.dll`. The port refused it
until the reporter found the DLL online and copied it in. msdia80 was in
`X2_MODULES`, so install validation required it and the mapping loop mapped
it.

## Cause

msdia80 is the VS2005 DIA SDK, not part of the game:

- No module imports it or contains its name.
- Only msdia80 itself carries the DiaSource class ID, so nothing asks COM for
  it.

libIGCore's library sweep lists `%s\*.*` with `FindFirstFileA` and
`FindNextFileA` and loads every `.dll` it finds (C148). msdia80 only ran
because it was in the folder. Installs that have it most likely got it from
the DirectX runtime the installer offers.

## Fix

msdia80 moves to `X2_OPTIONAL_MODULES`:

- Setup no longer asks for it.
- `guest_modules_register` maps it when the install has it, so the sweep
  still finds it loaded.
- `bootstrap.py` checks its hash only when it is present.

## Proof in the product

On 2026-12-15, `manual-continue` ran on a symlink copy of the install without
`msdia80.dll`:

- The log says it is not mapped.
- No LoadLibrary failure or engine warning names it.
- The Continue reached gameplay (`after-manual-continue.png`).

The same case on the full install maps msdia80 and gives the same 3/4. The
"destination map opened" check fails in both runs.
