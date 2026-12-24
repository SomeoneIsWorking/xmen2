---
id: 220
title: Fights dip on the phone
status: resolved
symptom: On the HONOR phone the frame rate drops during fights; ordinary walking is better
state_items: S010, S018
tags: performance,android,combat
created: 2026-12-22
updated: 2026-12-24
---

# 0220 — Fights dip on the phone

Reported by the user on 2026-12-22 for the HONOR phone. The phone then held 0.2.0, built on
2026-11-03, so that is most likely where the dips were seen. Related: 0201 (ordinary gameplay on the
same phone), 0194, 0182, 0187, 0141.

## What the phone's own log shows

The user's session of 2026-12-20 on 0.2.0, 1554x720, one heartbeat every 5 s:

- Typical play has a median frame of 20-28 ms. The worst stretch, 12:59:36 to 13:00:16, has a median
  of 31-49 ms and a p99 up to 58.7 ms.
- In that stretch no block was translated, no code was evicted, no hand-off waited longer than 1 ms
  and the swapchain wait stayed at 0.18 ms. The engine enters about the same number of blocks per
  second at 25 fps as at 50, so the dip is guest CPU work per frame.
- Draws per frame rise from about 250 to 350-450.

Between that build and v0.5.0 nothing changed on these paths except that the game now renders at the
screen's native size.

## The repeatable fight

The autosave's party in `act1/deadzone/deadzone2` against ten invulnerable `_ms_ss_mikhailranger_a`,
hidden, 20 s after a 20 s idle window in the same place.
Instructions retired per frame on the main thread, x86-64, `perf record -e instructions:u`. Two runs
of one build differ by about 2%.

**The figures up to 2026-12-22 hold the computer-controlled fight only.** The runs did not set
`virtual_pad=1`, so every press was refused and the active hero never attacked. With the presses
landing (57 set, none refused, 2026-12-23) the published builds take 44.1 M (v0.5.5) and 37.5 M
(v0.5.6) per fight frame, 26.1 M and 22.0 M idle: within the spread of the figures without them.

| | idle | fight |
|---|---|---|
| v0.5.0 | 34.8-37.9 M | 79.1-79.2 M |
| with the native sweep | 33.5-34.0 M | 52.1-53.2 M |

Frame times of the published builds on the ROG Ally, alone on the machine, with the presses landing,
six rounds of 20 s with the order swapped each round (2026-12-23), medians:

| | typical | p95 | p99 | worst |
|---|---|---|---|---|
| v0.5.5 | 8.3 ms | 12.2 | 14.4 | 17.7 |
| v0.5.7 | 8.0 ms | 12.1 | 14.1 | 17.6 |

The rounds of one build spread wider (typical 7.3-9.0 ms) than the builds differ, so the 15% fewer
main-thread instructions do not show in this fight's frame times there. Each build had one round with a
single frame of 33-34 ms, cause not known. Two rounds are too few: they had shown v0.5.6 with worse slow
frames.

## What the ARM64 translator still sends to calls

Guest instructions that reach a host call on ARM64, counted from the fight's block entries (the x64
profile, `jit_arm64_*.c` at `9a1ad55`). A fight frame runs about 3.0 M guest instructions, and before
the SSE multiply below went native it made about 49,000 such calls, 33,000 of them that one
function's MULPS and ADDPS. Left: ADC/SBB about 3,000-4,000, FILD about 2,000, IMUL whose flags are
live (at most 8,000), DIV 400-1,300, REP MOVS 400, FSQRT 400, FSIN and FCOS 200 each. The game uses
no FCOMI. The larger cost was not a call: each inline x87 form read its operands from the guest's
register file and wrote the result back, about 43 instructions, where x64 keeps them in host
registers. x86port `7163582` keeps them in host registers on ARM64 too (below).

## Causes removed

- **The swept collision trace** (`0x005fd0f0`, decomp `docs/notes/collision.md`). Every character
  moves and finds the ground through it. A fight frame tested about 2,200 triangles at about 11,000
  instructions each, every x87 instruction and every vector helper on its own. It is a native
  override now, box walk and triangle test, with the guest keeping what a hit does.
  `collision.sweep_verify` matched every box, every walk without a hit and 8,388,608 triangles of the
  fight against the guest's bodies, bit for bit.
- **Triangles the sweep cannot reach** (`sweep_trace.cpp`). The trace carried every triangle of a reached box into the sphere's
  space and ran the whole test on it. Now the triangle has to pass the box test its node passed first. Three million
  triangles recorded in a fight, replayed without the game on x64: 1,565 M instructions before, about 500 M after; nine
  of ten triangles stop there, and all 24,389 that touch the sphere are still found. In the fights measured the two
  steps took 0.45-1.14 M main-thread instructions per frame before.
  `collision.sweep_verify` held 8,388,608 of them to the guest's own test.
- **The scripted-event queue's bookkeeping** (`cutscene_event_player.cpp`). Every effect, sound and
  delayed hit of a fight goes into it. Each insertion read and checked the whole queue twice and
  compared the two lists pair by pair, for a cutscene watcher that only exists during a cutscene, and
  every frame checked the whole queue again before asking whether anything was due. An unwatched
  insertion is the guest's alone now, and the queue is checked when an event is about to run: about
  520,000 instructions per fight frame before, about 240,000 after, of which the insertion's 193,000
  are gone whole. `test_cutscene_event_player` and the `cutscene-skip` live case pass.
- **The map** (`0x0059fa70`, decomp `docs/notes/hud.md` "Minimap"). All of its vertices, about 720 in
  the test fight, are built again on every frame it is on, fighting or not, and each asked the fog up
  to five times and the distance once through calls and x87. Native now (`automap_mesh.cpp`), with the
  same vertices written: main thread 33.6-34.0 M instructions per idle frame before, 29.3 M after, and
  52.1-54.4 M per fight frame before, 48.8 M after; by the ARM estimate 13.8 M to 9.2 M of guest code
  on an idle frame and about 4.6 M less on a fight frame. `automap.mesh_verify` matched 4,194,600
  vertices with the guest's.
- **Quaternions and points** (`ig_animation_math.cpp`: libIGMath's `slerp`, `getRotationMatrix`,
  `transformPoint`, `transformPoints`). Several per bone of every animated character, and per vertex
  of the trails, each up to 130 x87 instructions through a block exit and back. Native, and called
  from inside the translated CALL: 48.8 M main-thread instructions per fight frame before, 44.5 M
  after, 29.3 M to 27.6 M idle; by the ARM estimate 21.1 M of guest code per fight frame to 16.0 M.
  `math.animation_verify` matched 2,097,152 answers with the guest's.
- **The animation decoder** (`enbaya_decoder.cpp`, decomp `docs/notes/animation.md`). A playing
  animation moves every track by its velocity on each of its steps, and every bone asks for the two
  poses around the time. An animation that starts over runs all its steps up to that time in one
  frame, so its cost comes in lumps. The step and the question are native: by the ARM estimate
  620,000-940,000 instructions of guest code per fight frame before, 220,000 after.
  `animation.decoder_verify` matched 1,048,576 answers with the guest's.
- **The SSE matrix multiply** (`0x100192a0`, `ig_matrix.cpp`), used by every bone and transform node.
  x64 runs it as is; on ARM64 each of its 28 vector operations was a call and its other vector moves
  went a word at a time. About 1,170 multiplies per fight frame, so about 33,000 calls per frame
  before and none after. `math.matrix_verify` matched 2,097,152 products with the guest's.
- **Particles** (`point_sprites.cpp`, decomp `docs/notes/particles.md`). Every live particle of every
  effect is moved, coloured, sized and turned, then drawn as six corners, on every frame, through about
  forty virtual calls each. Both halves are native: main thread 26.8-28.5 M instructions per idle frame
  before, 25.8-26.1 M after, and 45.6-46.9 M per fight frame before, 41.7-44.3 M after; by the ARM
  estimate 14.7-16.7 M of guest code per fight frame to 13.4-13.5 M, and 7.4-7.9 M to 6.1-6.3 M idle.
  `gfx.particles_verify` matched 65,536 answers with the guest's.
- **Ribbon trails** (`trail_ribbon.cpp`, decomp `docs/notes/trails.md`). Every trail is built again on
  every frame, up to 174 vertices, each through about ten calls. Native: on x64 the trail's body, the
  vertex writer and the vector functions took 310,000-400,000 instructions per fight frame before; after,
  the trail takes 15,000-45,000 and other callers of the same functions 110,000. By the ARM estimate the
  body alone was 260,000 of 6.1 M. `gfx.trails_verify` matched 524,288 vertices with the guest's.
- **Float values between instructions on ARM64** (x86port `7163582`). The translator read every x87
  operand from the guest's register file and wrote every result back. It keeps them in D8-D15 across a
  run of instructions now. Counted under qemu-aarch64 on the fight's 600 most-run blocks, 72% of its
  translated code, over ordinary float data and without the helpers they call: 11.8 M instructions per
  fight frame before, 10.8 M after; the float-heavy blocks take a third to a quarter of what they did.
- **The x64 translator** (the same x86port revision). Guest registers and SSE values stay in host
  registers across a block, and flags nobody reads are not recorded: main thread 25.8-26.1 M
  instructions per idle frame before, 22.4 M after, and 41.7-44.3 M per fight frame before, 36.5 M
  after. This does not reach the phone.
- **The x64 translator again** (x86port `b997beb`). A block that loops on itself keeps its registers
  between rounds, blocks run on through short forward jumps, and fewer flags are recorded. The memory
  owner now also keeps the first and last 64 KB of the guest's space unmapped, so `[register + offset]`
  is the host's own addressing with no wrap. Main thread, three rounds each: 24.0-24.1 M instructions
  per idle frame before, 20.8-21.2 M after, and 35.0-38.7 M per fight frame before, 31.9-33.1 M after.
  This does not reach the phone.
- **Shadows** (`gpu_shadow.cpp`, `shadow_policy.cpp`, `gpu_vertex_bounds.cpp`). Recording them was 18%
  of a fight's main thread. Each of about 295 casters per frame was drawn four times, once per tile of
  the map, with a viewport, a scissor, a matrix and a draw each: about 1,180 shadow draws beside 360 for
  the picture. A caster is one draw now, which places it in every tile it is wanted in and clips it
  there, so 295 draws; and it is left out of the tiles where no shadow of it could be sampled, by the
  box of its vertices, measured once per upload, against the part of the view the tile serves (13% of
  the tiles in the test level, whose light points nearly the way the camera looks). Main thread, x64:
  20.8-21.2 M instructions per idle frame before, 16.0 M after; 31.9-33.1 M per fight frame before
  this and the trails, 24.0 M after both. The graphics card's vertex work falls only by the tiles left
  out. Old and new passes over the same paused scenes differed in at most 25 pixels, by 2 of 255.
- **The shadow constants** (`gpu_shadow.cpp`, `d3d8_fixed.frag`). Every shadow receiver's draw cleared a 452-byte
  record, copied the frame's constants into it, copied 384 bytes of that into its own fragment block and pushed them,
  though they are the same for the whole frame. They are a block of their own now, pushed once per frame: about 360
  draws of a fight frame pushed 480 bytes of fragment constants each before and 112 after, and the two copies are gone.
- **Room for eight lights** (`gpu_vertex_uniforms.cpp`, `d3d8_vertex_stage.glsl`). Every draw pushed the vertex
  block whole, 1,216 bytes, 640 of them the light array, lit or not. The lights end the block now and only those a draw
  uses are pushed: 576 bytes for an unlit draw, 80 more for each light.
- **The box visibility test** (`box_cull.cpp`). The scene walk asks about 3,000 boxes a frame whether they are
  in view. Each answer worked out seven sums and their bounds again from the matrix, and every box that crossed the
  edge of the view, plus the rest the bound left open, had all eight corners computed as well. The planes, the guard
  band's included, are prepared once per matrix now, and a box is its centre and half extents against them. The test
  itself took about 950,000 main-thread instructions per fight frame before and about 105,000 after, and half
  of the corner work around it is gone. `sg.box_cull_verify` matched 16,777,216 answers with the guest's.
- **A camera matrix nobody read** (`d3d8_lighting.cpp`). Every lit draw multiplied its world and view matrices for the
  light dump, a diagnostic that is off; the dump multiplies them itself now, for the draws it prints. The product the
  draws and the shadow passes do need (`gpu_matrix.cpp`) works a row at a time instead of an element at a time.
- **A view or projection that changed between two boxes** (`box_cull_override.cpp`). The scene walk's box test ran the
  game's own body whenever the matrix pair was not the one its last answer used: matrix product, eight corners, classify
  and the calls between them. That was about 390 of 2,840 boxes per fight frame, and is none now: the test multiplies the
  pair itself and leaves the product where the game keeps it. `sg.box_cull_verify` matched 16,777,216 answers, the
  product included, with the guest's, and none was left to the guest.
- **Walking to what is out of view** (`box_cull_override.cpp`, decomp `docs/notes/scene_walk.md`). The scene walk went
  through three functions of game code and a virtual call for each node before and after its box test, though four
  nodes in five turn out to be out of view and end there. A step over the walk's dispatch answers those itself, and
  goes on through the neighbours of one that are out of view too, so the game's code sees only nodes that are drawn or
  opened. Most of what was left was waiting for each node and its box to arrive from memory: the next ones are asked
  for ahead now. By samples of a fight's main thread, the walk's game code was 9.3% of the frame before and 2.8% after,
  where the step itself costs about 290,000 of 20 M instructions. `sg.box_cull_verify` matched 16,777,216 answers and found every box the step expected to be asked for asked for.
- **256 light slots per lit draw** (`d3d8_state.h`, `d3d8_lighting.cpp`). Every lit draw looked at all 256 of
  Direct3D's light slots to find the few that are on. The lights that are on are a set of bits now and a draw goes
  through those: by samples about 270,000 main-thread instructions per fight frame before, 72,000 after.
- **Finding a Direct3D object** (`d3d8_com.cpp`). Each buffer or texture the game binds was found by reading a mark
  and a number out of the game's memory, then a list, then the object: three waits for memory. A table by address
  finds it in one before the object itself: about 470,000 per fight frame before, 370,000 after.
- **The stamp on every host call** (`guest_clock.cpp`) divided to turn nanoseconds into seconds; it multiplies:
  116,000 per fight frame before, 56,000 after.
- **Looking for the pipeline of a draw** (`gpu_pipeline.cpp`, `gpu_shadow.cpp`) compared a draw's state with every
  known one from the first on. The last answer is tried first, since draws come in runs of one state: comparisons
  took about 210,000 per fight frame before, 150,000 after.
- **Calling a Direct3D method** (`d3d8_com.cpp`, `x86_thunk_probe.cpp`, `x86_hotep.h`). Each of the more than 3,000 calls
  in a fight frame looked up its method in two tables, looked up its object again even when it was the device itself, and
  wrote the bookkeeping of a timing diagnostic that is off. The method's record holds all it needs now, the
  device is remembered, and the diagnostic is one test. By samples the way to a method cost about 560,000
  main-thread instructions per fight frame before and 350,000 after, part of it the next two entries' doing.
- **Every world matrix the game sets** (`ui_transform.cpp`). The port keeps a copy of the engine's matrices for the button
  pictures in text, so each of about 360 matrices per frame left the translated code, ran the game's function in a
  nested run and came back. For a world matrix that function only hands back the address it was given, so the port
  answers it where it is called, copy included: about 260,000 instructions per fight frame went on the round trips
  before, none now. Projection and view matrices, a few per frame, still run the game's function.
- **Button pictures in text, on every draw** (`prompt_glyph_batch.cpp`, `d3d8_before_draw.h`). The port stepped into
  the function that settles the drawing state before each draw, to put the pictures in at the right moment. It ran for
  every draw, about 215,000 instructions per fight frame, though only some text draws carry a picture. Now a
  text draw with pictures waiting asks for them to be drawn just before it reaches Direct3D, and no other draw is touched.
- **The ARM64 translator** (x86port `893a5d8`), the one the phone uses. On an Apple M-series Mac, two runs of each
  version: 35.8-35.9 M main-thread instructions per idle frame before, 30.1 M after, and 46.4-47.6 M per fight frame before,
  39.9-40.1 M after.
- **Moving characters' vertices with their bones** (`skin.h`). Each vertex of a mesh was a function call that worked out x and y
  together and z on its own, and each bone's matrix row was loaded in parts. A row is one load and one multiply now,
  inside the mesh's own loop: about 800,000 main-thread instructions per fight frame before, 460,000 after.
  `math.skin_verify` matched 65,536 meshes with the game's own code, bit for bit.
- **The turn of a spark or glow sprite** (`point_sprites.cpp`). The sine and cosine of each were worked out in the x87's
  80-bit arithmetic on x64: about 290,000 main-thread instructions per fight frame before and 33,000 after, in double.
  `gfx.particles_verify` matched 65,536 answers with the game's own code. ARM64 already used double, so this does not
  reach the phone.
- **The minimap's colours** (`automap_mesh.cpp`). Its vertices are made again every frame, and each looked up five places of
  the fog with ten conversions from a fraction and took a square root for the fade. The places are whole numbers now, worked
  out once per vertex, and only a vertex on the fading rim needs the root. A synthetic map of 700 strips took
  950,000 instructions and 1,550,000 cycles per build before, 670,000 and 210,000 after, on x64; 105 million vertices of
  random maps came out the same as before.
- **The ARM64 translator again** (x86port `0d1e23c`): translated code takes half the room, 37 MB of it before and 17 MB after
  over the same test on an M2 Mac, and a standing frame took 24.6 M instructions before and 23.6 M after. The fights of that test
  differed too much from each other to compare. Its option to forget flags between blocks (`x86p_jit_engine_set_flag_flow`)
  saved 1% more of a standing frame and no measurable part of a fight, so the port leaves it off.

## Code translated the first time it is reached

Asked on 2026-12-24: do the dips come from translating code in the middle of play? Nothing is kept between starts.

- The phone's worst stretch above had no translation in it, so those 40 seconds were not caused by it.
- On the PC, by 5-second heartbeats: 65,600 of a run's 71,200 blocks are translated while booting and loading, 3,500 on
  loading another area, and 0-45 per heartbeat in ordinary play. A fight's first 20 seconds took 5,900 more, up to 3,400 in
  one heartbeat, and then 25-35 per heartbeat. So it can cost the first seconds of a new area or fight, not a whole fight.
- The heartbeat has a `translating:` line now: blocks and time per stretch, and for the frames over 25 ms how many had
  translation in them, how much of their time it was and how many would not have been slow without it
  (`translation_frames.cpp`, x86port's `translate_ns`). On the PC a block takes 6-10 us. The first 15 s of a fight
  translated 4,268 blocks in 33 ms, spread over 4,012 frames, none of them slow. Loading Dead Zone 2 had four slow
  frames of 1,305 ms together, 22 ms of it translation. No frame of the run was slow because of it.
- So a list of reached blocks kept between starts is not built. The next phone run gives the same line there.

## Closed

On 2026-12-24 the user played v0.5.18 on the phone: performance is good. What remains are short stops, taken to be the graphics
driver building a shader the first time it is needed, and those are accepted.

The cause was fight work done again every frame, or more often than it was needed, by many owners; each fix is listed above.
