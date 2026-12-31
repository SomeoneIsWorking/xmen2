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

Nothing the game holds stops it. Tried on the PC on 2026-12-31: a new process goes on about a third of a second after its
start.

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
| Films | `movie.cpp`, and three threads of the original decoder, which stand idle | file and second; decoded again up to there, silently |
| Network | `ws2_32` | not: the online game is over |
| The port's native parts | file-scope state in `src/native` and `src/mods` | named by each owner with `X2_KEEP` or `X2_KEEP_BY`; what draws with the game's models gives them back first (`X2_PUT_AWAY`) |

## How a thread is made again

A thread that waits stands at the entry of an imported call: the call changes its registers only when it returns, so they
are whole, with EIP at the call. A new host thread gets them and goes on there with `engine_resume`, which enters the
call anew. A thread that suspended itself is put after that call. A timed wait starts over. The thread's
`tsc` is written beside. This holds while the thread
has one guest call on its host stack (`x86_guest_call_stack`).

## Where it is taken

At the entry of the game's frame function (`0x00401d70`): one guest thread is running, and only one guest call stands on
the host's stack. The game goes on by calling that function again. Memory is about 350 MB, of which 56 MB are not zero.

On Android the game's thread stops inside the first event pump that hears the player leave, and nothing says when the
process is ended. So `event_pump` takes events in at that same entry and nowhere else, on every platform, once the
game runs its frames; its one message loop (`libIGDisplay.dll`, `0x10006430`) empties the queue and never waits for a
message. A level that loads is one long frame: the player's leave is heard and kept when it has loaded, and drawing
meanwhile, without a surface, is SDL's to refuse. The file is written there and then, in about a quarter of a second on
the Ally, and removed when the player comes back. `GET /ui/background` leaves in the same way on the PC. A build reads
back only its own file, which it knows by its linker's build id.

## Order

1. Done: save, end the process, start, load, go on, seen in the game: in a level, a menu with an open page, a
   conversation, the middle of a cutscene and of a fight; suspended again after going on; the next map; a save made
   afterwards; with two mods on.
2. Done: `shared/game-suspend` keeps the file, about 26 MB, in `suspended` beside the saves. Another version, or a mod that
   is gone, is refused with a message and the game starts as usual. It goes on at the next start by itself, except from
   openSU, which says whether. Quitting the game removes an older one.
3. Done: openSU's `suspend` and `resume`; its `port_check --suspend` passes. Not offered during an online game.
4. Done: in the middle of a film, which plays on from the same shot and can be skipped.
5. Android: leave with Home, `adb shell am kill`, open it from the launcher. Written, and tried on the Ally: left, come
   back to, left again, ended, and on at the same moment. Shown on the user's phone, 2026-12-31: force stopped, opened,
   and on where it was, much sooner than a cold start.
6. A cover with "Loading" stands over Android's empty window from the tap to the first picture (`start_cover.h`), at every
   start and after setup: the user found the screen blank until the game was on again.
