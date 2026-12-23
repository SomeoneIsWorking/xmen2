---
id: 230
title: a hostile player in an online or LAN game could reach files and programs outside the game
status: resolved
symptom: network data trusted by the 2005 game could break out of the guest into the player's machine
state_items: [S002, S023, S026]
tags: security,network,lan,friends,files,crt,d3d8,winsock
created: 2026-12-22
updated: 2026-12-22
---

# 0230: online play and the player's machine

An audit asked for on 2026-12-22, before online play is offered to more people.

## The rule

The retail network code trusts lengths and strings a peer sends, so a peer is assumed able to take
over the guest: write any guest memory and call any import with any arguments. What must hold is
that the host stays out of reach. Each import therefore checks what the guest hands it, and nothing
relies on the game's own checks.

## What could be reached, up to v0.5.3

| Way | Cause | Fix |
|---|---|---|
| Host stack | `sscanf` `%s` and `%[` filled a fixed host buffer without a bound; `printf` read and wrote past its buffers | Scans write straight to checked guest memory; every directive's output is bounded (`crt_format.cpp`) |
| Host memory | `fclose` on a standard stream, `ctype` calls outside the table, overflowing `calloc`/`qsort` sizes | Range checks (`crt.cpp`, `crt_stdio.cpp`) |
| Host memory | A `setjmp` buffer kept after its function returned | Buffers belong to their thread and frame and end with it (`x86_setjmp_frame_*`) |
| Host memory | D3D8 objects of the wrong kind, overflowing texture and draw sizes | Kinds checked, 64-bit sizes, limits as on the hardware of the time (`d3d8_texture_layout`, `d3d8_draw_range`) |
| Host memory | A forged heap block header, ADPCM step index, and strides or offsets carried past the guest's window by native replacements | Refused; the guard beside guest memory is 1 MB on each side |
| Any file | `..`, and a save drive that was the whole user-data folder, which also holds settings, logs, the registry and the friends identity | One resolver, `guest_path_of`: reads stay in the install or the save drive's `Activision` folder, writes only in the latter |
| Environment | `getenv`/`putenv` were the player's own | The guest has its own empty one |
| Other local programs | A friend's datagram named any UDP port of this machine | Lucent's `VirtualLan` delivers only to a port the game has open now, and nothing when the game does not say (`d3f9da4`) |

Programs and libraries were not reachable: the game imports nothing that starts a program,
`LoadLibraryA` answers only for the game's own modules, and `GetProcAddress` only for guest
exports and import thunks. The control channel is off unless asked for, and is loopback only.

## Who can reach the game

- **By code**: only a holder of the code. Datagrams are sealed with the meeting's keys.
- **On the LAN**: anyone on the same network, with no code, as in 2005. Options > Gameplay > LAN
  Games says so, and Off drops everything that is not from this machine or a friend. The list of
  games heard has an end, as senders name themselves.

## Links

A link inside the install or the save folder is followed. The guest has no call that makes one, so
a link there is the player's own, such as a save folder kept on another disk or in a synced folder.

## Checks

`vformat`, `win_path`, `winsock_host`, `guest_heap`, `d3d8_draw_range`, `d3d8_texture_layout`,
`audio_adpcm`, `lan_presence_policy`, the D3D8 binding and jump self-tests, and Lucent's
`p2p_virtual_lan` feed hostile input through the shipping code.

The game's own parsing is unchanged: a hostile peer may still crash or cheat the game.
