---
id: 307
title: The game goes on at the exact moment it was left
status: in-progress
created: 2026-12-31
---

The user wants a game Android has killed in the background to go on at the very moment it was left, and openSU's
"Suspend game" is the same feature with the same owner. It is what an emulator's save state is: stop the game between two
frames, write its memory, its threads and what it holds from the system, and make all of it again in a new process. An
online game being over is fine.

It is shown on the PC first, through openSU's `suspend` and `resume`, then on the phone.

## Who owns what

- `shared/x86port`: writing and reading guest memory and processor contexts; agreed with bl2, whose port needs the same.
- `shared/game-suspend`: the file, its compression and versions, Android's leave and openSU's link.
- Here: the objects below, and the port's own native state.

## What the game holds, and how each is made again

Read from the code on 2026-12-31; nothing is tried yet.

| what | where | made again from |
| --- | --- | --- |
| Memory | `guest_memory`, a table of mapped pages, all below 848 MB | the pages and their protection, at the same addresses |
| Heap | `guest_heap` | its lists are in guest memory; the heads (`g_bin`, `g_binmap`) and counts are written beside |
| Reservations | `kernel32_virtual`, two small tables | the tables |
| Threads | `threads`, 16 and the main one, one running at a time | record, registers, fs base, TLS; each enters again the call it stood in |
| Events, semaphores, mutexes | `kernel32_handle_table` | plain fields; whoever waits looks again |
| Files | handles, and 64 of the C runtime's (`crt_stdio`) | path, mode, position |
| File mappings, searches | the handle table | path and range; the search's pattern and place |
| Textures, vertex and index buffers | `d3d8_resource` | record, and the bytes, which stay in guest memory |
| Surfaces, render targets, depth | `d3d8_surface` | record; one that is only on the GPU is drawn again by the next frame, or read back |
| Shaders, state blocks, the device's state | `d3d8_vertex_shader`, `d3d8_stateblock`, `d3d8_device` | the tables |
| Sounds | `dsound`, `dsound_mixer` | record, samples, place |
| Timers | `winmm` | deadlines against the guest's clock |
| Time | `guest_clock` | goes on from the time that was left |
| Input devices | `dinput_*` | record; the real pads are found again |
| Imported functions | `x86rt_native`, an address by order of first use | the table by name, so the same addresses mean the same functions |
| Movies | the original decoder's threads and files, as above | nothing of its own |
| Network | `ws2_32` | not: the online game is over |
| The port's native parts | file-scope state in `src/native` and `src/mods` | to be gone through one by one |

## How a thread is made again

A thread that waits stands at the entry of an imported call: the call changes its registers only when it returns, so they
are whole, with EIP at the call. A new host thread gets them and goes on there with `engine_resume`, which enters the
call anew. What is written beside: how long a timed wait still has, and the thread's `tsc`. This holds while the thread
has one guest call on its host stack (`x86_guest_call_stack`).

## What could stop it

- **The host's own call stack.** A native function of the port that called guest code, which then waits, has frames that
  no file holds. Where each thread stands between two frames is looked at first. The main thread can be taken at a place
  of our choice; the others only where they wait.
- **The port's native state**, spread over about 150 files. What only counts or caches is left out; what the game's
  behaviour depends on is written.

## Order

1. Where every thread stands, in a level, a menu, a movie and a loading screen.
2. On the PC: save, end the process, start, load, go on, in a level. Then a menu, a conversation, a cutscene, a fight.
3. openSU's `suspend` and `resume`, then Android: leave with Home, `adb shell am kill`, open it from the launcher.

A version that only puts the team back at its place in the level is the stopgap if step 2 shows something that cannot be
made again. Which one it was is then written here.
