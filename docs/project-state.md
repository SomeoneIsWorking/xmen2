# X-Men Legends II project state

## Comparison baseline

The baseline is the unmodified 2005 Windows PC release of *X-Men Legends II* running on Windows or
through Wine, with its original Direct3D 8 renderer, PC control defaults, prompts, settings, loading,
and save flow. The port's intended differences are Wine-free native execution and a modern native-PC
presentation, controller, settings, packaging, and diagnostics experience without changing the game.
One deliberate gameplay delta is on by default: `gameplay.extraction_revive` (S024), `free` unless set to `off`.
Saving adds five rotating autosaves (only on stepping onto an extraction pad), listed in
Load Game and announced on screen (S015); retail has no autosave.
F8 opens the in-game bug report (S027); the game binds no F8.

This is the authoritative inventory of what the port demonstrably does now and
what remains partial, blocked, or absent. Epic intent belongs in
[`project-goals.md`](project-goals.md), atomic work in [`issues/`](issues/),
ownership in [`codemap.md`](codemap.md). The title's decomp,
[`external/xmen2-decomp`](../external/xmen2-decomp) (SomeoneIsWorking/xmen2-decomp, MIT), holds the
symbol map, the RE notes and the ordered binary-evidence chain in its
[`re-frontier.md`](../external/xmen2-decomp/docs/re-frontier.md); the port's guest addresses move to
constants generated from that map ([plan 212](plans/0212-addresses-from-the-decomp-symbol-map.md)).

States: `verified` means the stated outcome was observed with durable evidence;
`partial` names both the demonstrated subset and the exact remaining gap;
`blocked` names its blocker; and `missing` means the capability is absent.

## Current focus

**S003 — a dropped item can be usable and undrawn** ([issue
202](issues/0202-a-dropped-item-can-be-usable-and-undrawn.md)).

## Capability inventory

| ID | Capability or outcome | State | Factual dependency | Goals |
|---|---|---|---|---|
| S001 | Fresh-clone provisioning and the default native launcher | partial | — | G001, G005 |
| S002 | Native-overrides + x86port-JIT gameplay execution | partial | S001 | G001, G002 |
| S003 | Faithful rendering of the reached game path | partial | S002 | G002 |
| S004 | Native Alchemy 2D/UI rendering above the D3D8 seam | partial | S003, S012 | G002, G004, G006, G007 |
| S005 | Native audio mixing and SFD movie playback | verified | S002 | G002 |
| S006 | SDL3 keyboard/controller/mouse input, assignment, and hotswap | partial | S002 | G002, G004 |
| S007 | Xbox-derived controller defaults and source-sensitive prompts | partial | S006 | G002, G004 |
| S008 | Port settings and input bindings in the game's own Options | partial | S003, S006 | G002, G004, G007 |
| S009 | Direct development boot into an initialized game | partial | S002 | G002, G004 |
| S010 | Measured frame and level-load performance | partial | S002, S016 | G003 |
| S011 | Wine oracle and evidence-backed differential RE workflow | partial | — | G002, G006 |
| S012 | A/B-toggleable native overrides and incremental engine replacement | partial | S002, S011 | G001, G006 |
| S014 | Apple Silicon macOS native host support | partial | S001 | G005 |
| S015 | Transactional autosave and direct retail Continue restore | verified | S002 | G002 |
| S016 | Live control, capture, input, and runtime diagnostic channel | verified | S002, S003 | G002, G006 |
| S017 | Linux AppImage packaging and no-terminal install setup | partial | S001, S008 | G005 |
| S018 | Android APK shell and measured mobile performance | partial | S002, S006, S010, S020 | G005, G007 |
| S020 | Platform-neutral touch play on any touchscreen | partial | S002, S006 | G005, G007 |
| S021 | Web (WASM + PWA) product with browser-side install | partial | S001, S020, W1, W2, W3 | G005 |
| S022 | Native Windows host package and CI release | verified | S001, S002 | G005 |
| S023 | Seamless LAN multiplayer without GameSpy's servers | partial | S002 | G002 |
| S019 | Proven shared Alchemy gameplay boundary and deferred MUA adoption | partial | S004, S006, S012 | G006 |
| S024 | Optional free or paid party revive at extraction points | partial | S002, S008, S016 | G004 |
| S025 | Touch menus drawn in the game's own art and style | verified | S004, S008 | G008 |
| S026 | Friends added by code from the game's own online menu | verified | S023 | G002 |
| S027 | In-game bug report: F8 holds the game and saves the player's words with the frame, run and save | partial | S004, S016 | G002, G006 |
| S028 | The desktop packages find a new version and update themselves from Options | partial | S008, S017, S022 | G005 |
| S029 | Anti-aliasing in Options > Video | verified | S003, S008 | G002 |
| S030 | Brightness slider in Options > Video | verified | S003, S008 | G002 |
| S031 | Skip for ordinary conversations, up to the player's next choice | verified | S002, S008 | G002 |
| S032 | "Loading" and a bar while the game starts and loads a level | verified | S002, S003 | G002 |
| S033 | Mods for the 2005 game added from Options > Mods, heroes included (plan 272) | partial | S003, S008 | G002 |
| S035 | Mods add up to 21 heroes, saves keep each by name (plan 303) | partial | S026 | G002 |
| S036 | A suspended game goes on at the same moment after the program ended (plan 307) | partial | S003, S026 | G002 |
| S034 | A friend who joins copies the host's mods and plays with them (plan 286) | partial | S026, S033 | G002 |

## State details and evidence

### S001 — fresh-clone provisioning and launcher: partial

Observed subset: earlier Linux x86-64 and Apple Silicon macOS cold-path runs
proved that zero-argument `./run.sh` enters the locked `uv` environment,
validates user-supplied game files, restores redistributable dependencies and
native assets without Ghidra, and launches the native D3D8-backed product. The
current bootstrap no longer emits guest code; it pins `jit-common` and
`x86port`, and runtime module discovery reads the user's PE images directly.

Evidence: C182 records a cold-path run after the virtual environment, native
assets, shared dependencies, and build tree were moved aside;
the launcher recreated the then-current inputs, presented frames, and passed
its launcher and CTest controls. Issue #125 records and tests the boundary that
maintainer-only `re-harness` is not a player bootstrap dependency.

The resolver was freshly reprovisioned against published immutable revisions
for `x86port`, `jit-common`, and Alchemy, including x86port
`1e46b0e51a5a8ba594a00e72e40ead618552a132`; each resulting checkout matched
its required revision and was clean.

Gap: C182 predates the current runtime-JIT bootstrap and therefore does not
verify the complete current cold launcher path. That path still needs one
fresh-clone-equivalent zero-argument run through provisioning, product build,
and launch; dependency reprovision alone does not prove the whole contract.

### S017 — Linux AppImage packaging and no-terminal install setup: partial

The repository now has a game-file-free AppImage staging path, portable UI
resource lookup, and a first-run setup screen (shared `setup-ui`: RmlUi in its
own SDL window, Browse opens the OS file dialog) that validates and remembers the
user's `XMen2.exe` directory in the OS configuration directory. It also accepts
a ZIP containing exactly one `XMen2.exe` at any nested path and extracts it
under that same user-data root through the shared safe ZIP implementation.
The same generated validator derives the native runner's complete original-PC
image set from CMake's `X2_MODULES` and rejects an EXE, selected folder, or ZIP
that lacks any required sibling image before replacing the prior selection.
ZIP preparation is staged separately and atomically replaces only a validated
extraction, so an invalid replacement preserves the prior working install.
`build/release/X-Men-Legends-II-x86_64.AppImage` was rebuilt through current
linuxdeploy after its embedded pre-0.19 `patchelf` was proven to leave `DT_INIT`
stale while rewriting modern Fedora ELFs, causing a loader-time SIGSEGV. The
packager injects an external `patchelf` 0.19+ into linuxdeploy's temporary
payload and sets its supported `NO_STRIP=1` mode, preserving RELR-bearing
libraries while retaining the deployer's dependency scan. It runs the deployed
binary before writing the image and rejects any loader crash or failed selftest;
the final artifact independently passes its fresh no-install setup-state check.
Its extracted 241-file inventory contains the launcher, native binary, desktop
metadata, and SVG icon, with no `XMen2.exe`; SHA-256 is
`d6f211d0f61543bf3a43a0dbee56e7c70ba69fa4a99493541a896217e63c04db`.
The 143-test combined gate passes (two explicit data/tool skips), including the
configuration path, executable validation, and transactional replacement seams.
This digest is published in the public
[`v0.1.3` AppImage release](https://github.com/SomeoneIsWorking/xmen2/releases/tag/v0.1.3).

Release `v0.5.9` (run `51298990704`, 2026-12-23, from `c7d90d76`) is the latest: AppImage, macOS ZIP,
Windows ZIP and APK with `SHA256SUMS.txt`, all matching. The unpacked `AppRun` of the downloaded AppImage
and the Windows ZIP under Wine each continued a save into its level. On an M2 Mac with macOS
26.7.3 the app passed its 16 graphics self-tests and played a scripted Dead Zone 2 fight, with the
shadows of the Linux picture; window, sound and controller were not checked there. The APK has not been
started.

Release `v0.5.8` (run `51242258059`, 2026-12-23, from `ee692151`): the game of v0.5.7 with
`AppRun` in the launcher's start list. All checksums match, and the unpacked `AppRun` of the downloaded
AppImage continued a save into its level. The other packages have not been started.

Release `v0.5.7` (run `51191224150`, 2026-12-23, from `8469f81a`): AppImage, macOS ZIP,
Windows ZIP and APK with `SHA256SUMS.txt`, all matching. The downloaded AppImage, its unpacked `AppRun`
started as RecompLauncher starts it, and the Windows ZIP under Wine each continued a save into its level.
The APK and this macOS app have not been started.

Release `v0.5.6` (run `51170724828`, 2026-12-22, from `6f274f9a`): AppImage, macOS ZIP,
Windows ZIP and APK with `SHA256SUMS.txt`, all matching. The downloaded AppImage and, under Wine, the
Windows ZIP each continued a save into its level. The macOS app started on
an M2 Mac without game files and passed its graphics self-tests; the APK has not been started.

Release `v0.5.5` (run `51150314516`, 2026-12-22, from `801b6e93`): AppImage, macOS ZIP,
Windows ZIP and APK with `SHA256SUMS.txt`, all matching. The downloaded AppImage continued a save into
its level and opened Play Online with a save; the Windows ZIP under Wine continued a save as a user
named Łukasz. A debug-signed build of the same commit reached the main menu on the Huawei tablet. The
macOS app has not been started.

Release `v0.5.4` (run `51139708483`, 2026-12-22, from `068b9230`): AppImage, macOS ZIP, Windows ZIP
and APK with `SHA256SUMS.txt`, all matching. The downloaded AppImage and, under Wine, the Windows ZIP
each continued a save into its level, started as RecompLauncher starts them.

Release `v0.5.0` (run `51070293307`, 2026-12-22, from `09b30b35`): AppImage, macOS ZIP,
Windows ZIP and APK with `SHA256SUMS.txt`; all four passed their checksums and the AppImage's
`--no-window --selftest` exits 77 (no install).

Release `v0.4.2` (run `50524236786`, 2026-12-19, from `8b398ca4`): AppImage, macOS ZIP,
Windows ZIP and APK with `SHA256SUMS.txt`; the downloaded AppImage passed its checksum and its
`--no-window --selftest` exits 77 (no install). The `v0.4.1` tag published nothing: its AppImage job failed on
Lucent's `<format>` under libstdc++ 11.

Release `v0.4.0` (run `48549219205`, 2026-12-10, from `b105c5f`) carries the AppImage, the
macOS ZIP, the Windows ZIP and the APK with `SHA256SUMS.txt`. The downloaded AppImage, started
with no arguments in a headless Gamescope, opened the setup screen within 0.5 s; the Windows
executable opened its setup window under Wine; the APK (versionCode 42) keeps the v0.3.2 signer.
The AppImage is published without a `.zsync`, which the release skill requires.

The release AppImage is built by `tools/appimage_container.py` in the shared Ubuntu
22.04 image (`shared/ubuntu-build-image`, 2026-12-19), with libc++ 20 linked statically since
Lucent's `<format>` broke the libstdc++ 11 build (v0.4.1 CI), against a static SDL3/SDL3_image/FreeType/FFmpeg prefix, and
the packager refuses any ELF needing glibc newer than 2.35 or libstdc++ newer
than 3.4.30. That build loads on a bare `ubuntu:22.04` (`--no-window
--selftest` exits 77, the no-install setup state) and its binary passes
`tools/live_case.py ranger-render` on Fedora 44. The AppImage catalog
([AppImage/appimage.github.io#6225](https://github.com/AppImage/appimage.github.io/pull/6225))
had rejected the ubuntu-26.04 build for needing GLIBC 2.38+, then v0.3.1 for
showing no window: its xdotool could not read SDL's UTF-8 `WM_NAME` under
`C.UTF-8` ([#198](issues/0198-appimagehub-finds-no-window-under-a-utf-8-locale.md)).
SDL3 now comes from the fork commit that stores an ICCCM `WM_NAME`; on a real
ubuntu-22.04 runner under firejail the setup prompt is found after 2 s.
The prompt is now the setup screen: under the tester's Xvfb (800x600,
`C.UTF-8`) it is found after 1 s at 800x540; choosing the real `XMen2.exe`
through the zenity dialog is accepted, remembered, and the game starts, and
choosing `alchemy.ini` shows "That file is not XMen2.exe." on the screen.

Gap: the interactive Browse flow has not been exercised on a clean Linux
desktop in this state record. The Android shell now has a native target,
setup/touch implementation, and ARM64 Cuttlefish install/menu evidence, but
the APK still lacks physical-device and performance evidence.

### S018 — Android APK shell and measured mobile performance: partial

The shared `android-port` framework owns Android Activity/SAF staging and has a
real ARM64 native target/Gradle assembly path. `android/` owns X-Men's setup UI
and publication after title validation. Android selection uses the same generated validator
before shared Android staging promotes files: it requires every loader PE image and
title-owned content sentinels spanning each boot-time asset family, so a
loader-only selection cannot become the retained install. Touch play itself is
S020, not this capability. An NDK 28
ARM64 build linked the combined `libmain.so`; the Activity now dispatches to its
exported `main`, Android launcher-icon resources compile with build-tools 36,
and release assembly refuses missing long-lived signing inputs instead of
emitting an unsigned APK. The 143-test combined native gate passes with the two
documented skips.

The Android build now pins Gradle 9.4.1 and Android Gradle Plugin 9.2.1, which
officially support this host's complete Java 26 JDK; the obsolete JDK 24 ceiling
is gone and the build rejects mismatched `java`/`javac` homes. A release assembly
completed all 50 AGP tasks under a one-day local verification key, and
`apksigner` verified its v3 signature; that artifact was deliberately not staged
as a release. The current setup is ZIP-only. The shared `android-port` Java
framework owns Activity/SAF staging, determinate byte progress, and resumable
staging under the package OBB directory. A resumed copy now verifies its staged
prefix against the reopened SAF source before appending; changed or truncated
sources are refused and their partial stage discarded. The shared Java contracts
pass, and the ARM64 debug APK assembles with this framework revision. Lucent remains the shared ZIP
extraction helper. The validated tree and the saves/settings profile now live in
a player-picked shared-storage folder (`AndroidDocumentTree`, `game/` and
`saves/`), reached from native code only through `src/native/host_files` and its
JNI document-tree backend; after a reinstall **Use existing install folder**
validates the folder in place and starts without a copy. On the API 35 x86_64
emulator on 2026-11-03 a plain `adb uninstall`, a reinstall and a re-pick of the
folder reached the main menu, and Load Game listed and loaded the autosave written
before the uninstall. An OBB install from an
earlier release is not migrated (one re-import). The user reported that the Android
setup and game path runs on a device. On the user's Huawei BKY-W09 tablet
(Android 12, 2800x1840) on 2026-10-28 the native touch menus answered real
taps (Options opened from its row's edge, Combat Music toggled by its card),
and the game fills the screen behind the hidden system bars: before
`android-port` a8e8e2f the hidden status bar's 72-pixel strip showed the
light theme's background, because a decor that fits the system bars keeps
their inset below API 35. The same pass loaded an autosave through Load Game,
walked by the stick, opened a Game Tip through the use-prompt button, and
stepped the team menu's cards, Details, Next Hero and its Stats, Gear and
Skills tabs and the PDA by finger, at 16.9 ms a frame; a tap ends the intro
movie playing at the time, one movie per tap. An API 35 x86-64 emulator installed the debug APK, and
its ZIP control opened Android's DocumentsUI picker.

A loader-image-only DocumentsUI fixture exposed an install-validation defect:
it could reach SDL without gameplay content. The validator now also rejects an
empty or non-PE32 `XMen2.exe` before promotion, so malformed retained data stays
in `XMen2SetupActivity` instead of launching SDL and failing inside `pe_map`;
the focused picker/archive tests and rebuilt ARM64 APK cover that boundary.
Canonical private-path containment prevents
Android's `/data/data` and `/data/user/0` aliases from rejecting a valid
selection. This proves the packaged first-run shell and its incomplete-install
refusal, not importing a complete install or gameplay. The revised touch/HUD layout still
needs installed-APK visual and input verification. The shipping control status
now exposes exact bounded p50/p95/p99 frame timings, and
`tools/android_qualify.py` refuses a less-than-20-minute or incomplete-scenario
named-device collection while recording PSS and thermal-service observations.
The former shared API 35 emulator, with a 16 GiB data image, imported the
complete 1.57 GiB ZIP and promoted the resulting 2.37 GiB installation under
app-private storage, proving bounded staging and complete-install validation on
a real APK. An earlier Android run reached the runtime-translated executable and
faulted after `igArenaMemoryPool` called
`igPthreadSemaphore::obtainResource` with an invalid `0xffffffec` semaphore
field. That apparent startup fault is now resolved: `libIGCore`'s
retained registry-backed `igFile` setup has no Android value, so opening
`sounds/badaudio.wav` returned null. `engine_file_path.cpp` super-calls that body
and, at its live allocator seam, passes the selected install through the
retained setter as virtual `C:\\`. The generic case-insensitive resolver now
begins below that validated install root because the Android app cannot
enumerate `/data`; its trace resolves the guest request to the real
`Sounds/badaudio.wav`. A current Android 13 Waydroid image therefore runs the
API-21 debug APK from a deliberate debug-only complete app-private source,
maps the PC images, and reaches the retail difficulty menu. Its ZIP selection still receives a persisted read grant, but this image's
external-storage `MediaProvider` copy path fails its AppOps package check after
accepting the grant. The earlier
API-35 emulator import remains the complete production-setup proof.

The Android RmlUi overlay originally disabled its font engine despite the shared
prefix supplying FreeType. It now consumes that prefix, renders the circular
analog/action overlay, and a held Light touch visibly advances the real game to
the difficulty menu. This proves the Android contact-to-title-input route and
menu-state overlay feedback, not full gameplay HUD relocation. Waydroid's
roughly 700 ms frames are an emulator diagnostic only, not Android performance
evidence.

The debug APK now accepts a bounded
`com.someoneisworking.xmen2.debug.boot_map` intent extra and passes it through
the existing `startFirstMission` transition; `act1/deadzone/deadzone1` is the
documented combat profiling map. This maintainer path has been assembled for
ARM64, but a complete-install combat run with this exact build still needs
device evidence.

The current debug APK (`0.2.4`, `arm64-v8a`) was installed on the disposable
ARM64 Cuttlefish target and an unsafe `../unsafe` extra stayed in setup with the
visible refusal; no game files were present after the intentional uninstall,
so the valid combat-map handoff remains unexecuted there.

The complete import path was also exercised on the ARM64 Cuttlefish device:
the foreground notification reported live bounded-copy progress, the staged
tree promoted successfully, and the game reached 36,518 translated blocks with
zero JIT refusals and no Android fatal signal. The title now handles the
missing MPEG-PS metadata with a bounded byte-zero replay and explicit MPEG
parser; the host and exact ARM64 standalone `i102.sfd` tests both decode 312
video and 458,656 audio frames. The packaged run now reaches the retail main
menu after the first-movie startup latency on ARM64 Cuttlefish; pause/resume
recreation, interactive gameplay, and the named-device performance gate remain
open. The
implementation boundary and its falsifier are recorded in
[`0145`](issues/0145-android-arm64-first-movie-probe-stalls.md).

A 2026-09-11 run of the rebuilt debug APK on that same ARM64 Cuttlefish device
reached the title screen through Vulkan at 1280x720, presented 209 frames, and
executed 108.5M JIT block entries across 79,315 translated blocks with zero
translation refusals; the loopback control channel's `Return` was accepted by
the guest at frame 203. That device cannot produce Android performance
evidence: `simpleperf` attributes 35.7% of samples to `[anon:swiftshader_jit]`
and 17.5% to the guest `vulkan.pastel.so`, and the guest CPU itself runs under
QEMU TCG, so its 815 ms p50 frame time measures the emulator. Two
host-independent CPU costs found during that run were fixed with tests rather
than timings -- x86port's x87 binary128<->ext80 conversion churn (exact bit
reassembly, 28,372 checks) and an ungated per-upload texture-luma scan (now
armed by `X2_TEXTURE_LUMA` and reported as NOT MEASURED when off). Two further
lever was implemented and measured: `libmain.so` now builds with hidden
visibility and `-Wl,-Bsymbolic-functions`, which removes all 4,709
self-resolving PLT slots (5,290 -> 576 JUMP_SLOT), 6,564 exported dynamic
symbols and 1.07 MB from the stripped library -- and changes frame cost by
0.19%, inside noise, so it is kept for size and load, never cited as a speed
win. A 120-second thread-attributed profile explains why and bounds what this
device can show at all: SwiftShader's four rasteriser workers are 85.2% of
samples, the port's own thread 7.2%, audio 6.8%, and x86port's translated guest
code 0.63% of the whole process. The one remaining port-side lever it does
expose is emulated TLS at the API 21 floor -- `__emutls_get_address` is 1.4% of
the port's thread, concentrated in the per-thread guest call stack -- which is
open. See
[`0147`](issues/0147-arm64-android-cpu-ext80-conversion-churn-and-an.md).
The named-device performance gate stays unmet.

First physical-device profile, Huawei BKY-W09 (arm64, Vulkan, 1280x720,
2026-09-11): gameplay ran at 88.2 ms/frame. Attribution came from the
heartbeat's frame-phase line plus two instruments added for it -- the swapchain
acquisition wait (`gpu_frame_timing_note_swapchain_wait`) and a control-channel
route that arms the hot-guest-entry-point probe on a released build
(`GET /performance/probe?n=`). The swapchain wait was 2.9 ms/frame, so the frame
is host-bound, not GPU- or compositor-bound. Host uploads were 25.4 ms/frame of
which 22.9 ms was submission: each of ~34 uploads per frame recorded its own
command buffer and submitted it, against only ~550 KB of actual data. Batching
the frame's copies into one command buffer (`src/gpu/gpu_upload_batch.cpp`) cut
host upload to 1.6 ms/frame, host draw to 8.6 ms/frame and the swapchain wait to
1.5 ms/frame, and the frame to 81.2 ms. The GPU layer is now ~10 ms of that
frame; the remaining ~70 ms is the D3D8 import boundary and guest execution --
the probe attributes 71% of crossing time to host imports, against ~1,490
`SetVertexShaderConstant` and ~1,200 `SetTextureStageState` calls per frame.
That boundary is the next target and the gate remains unmet.

Upload staging no longer allocates per upload. Each resource kept its own
transfer buffer and every upload cycled it, which SDL must answer with a new
allocation when the open command buffer has already referenced the old one --
so a buffer uploaded twice in a frame paid for two. Measured on the Dead Zone
map: 308,362 uploads had asked the driver for 57,856 transfer buffers, about
31 new GPU allocations a frame for roughly 550 KB of data, and `perf` put
35.6% of all cycles in the driver's virtual-address allocator
(`amdgpu_vamgr_find_va`) beneath `gpu_upload_stage`. `src/gpu/gpu_staging_ring.cpp`
writes every upload at its own offset in a shared page, which SDL states
needs no cycling, and cycles a page once a frame at the batch submit. Same map,
same route: frame wall 88.4 -> 49.6 ms, p50 82.0 -> 48.6 ms, host upload 85.04
-> 0.09 ms/frame, host draw 5.1 -> 1.0 ms/frame, and one transfer-buffer
allocation for the whole run. The picture is unchanged -- `deadzone-render` 6
of 6 and all 15 GPU selftests pass, including the two-generation upload-order
check (issue #182). This is desktop evidence for work removed, not Android
performance evidence; the same driver path is what a device pays for too.
On an x86-64 host the x87 forms now translate to inline host x87 code
(x86port `9e6de9f` onwards), so softfloat is no longer the desktop frame's
bulk: on 2026-09-23 Dead Zone ran unpaced at about 180 presents/s (5.6 ms)
with a flat profile, its hottest translated block (`igTraversal::dispatch`,
2.9%) stalled on the scene-graph node load. The native invert and x86port's
inline FSQRT (`e216eee`, which took the function helpers from ~1.8% to ~1.0%
of samples) then gave 203-217 presents/s on the same route. ARM64 has no host x87. On the
HONOR 600 (VKJ-NX9, Adreno 722), v0.2.10 spent about 45% of the game thread in
binary128 `long double` softfloat; v0.2.11 (x86port `b2a7bed`, x87 helpers on
raw 80-bit storage through host doubles) runs Continue gameplay at about 56
presents/s (281 per 5 s heartbeat) against about 40 before. Caveat (#191):
on 2026-09-26 the phone's Continue restored a Dead Zone autosave taken inside
the level's opening script, with the party undrawn; phone rates measured on
that Continue scene exclude hero draws and need re-measuring from a fixed save. A 20 s simpleperf
of that build: the game thread is CPU-bound, about one third in the x87
helpers and their ext80<->double conversion, one third in translated code, 5%
in the Adreno driver. x86port `ce89082` (in v0.2.13) emits x87 arithmetic
inline in the ARM64 JIT on host doubles: 272 -> 55 ns per operation under
emulation, not yet measured on the phone. A census of the ARM64 translator
over the title's 16,451 functions (x86port `tools/jit_coverage.c` under
`qemu-aarch64`, corpus from `tools/jit_corpus.py`) then found it calling
`x86p_cond` for 2,673 conditions where x64 called it for 428, 2,241 of them
JP/JNP after MSVC's `fnstsw ax; test ah, imm` float compare, and still calling
`x86p_alu` for every SHL/SHR/SAR. x86port `3013ffb` lowers parity and the
shifts inline; the census now matches x64's 428. x86port `db866fd` drops
the per-access bounds check under the reserved arena's guard page, as x64
already did, and keeps the mapping base in a register: one block of three
guest accesses went from 68 to 41 host instructions. None of these is yet
measured on the phone.

Gap: x86port now has an ARM64 emitter and runtime backend, but Android
executable-memory, ABI, instruction-cache, and representative gameplay
qualification are still incomplete; neither the test interpreter nor bounded
per-block fallback can substitute for that host evidence. A publishable APK also requires a stable physical Android test device,
full-gameplay HUD verification, the maintainer's long-lived keystore, and
measured named-device performance. The required setup, touch-zone mapping, and
device/thermal/frame-time evidence gate are specified in
[`android-release.md`](android-release.md); desktop and Apple Silicon results do
not count as Android performance evidence.

### S002 — native-overrides + x86port-JIT gameplay execution: partial, current focus

Observed subset: `x2native` maps and initializes the original PE images at
runtime, executes every non-native path through
`shared/x86port`'s x86-64 or ARM64 JIT, and supplies the reached
Win32/CRT/DirectInput/DirectSound/D3D8 boundaries. Native overrides hand back to
the shipping dispatcher by module plus address and can call their original
guest bodies through the JIT. Observed JIT runs have traversed menus, movies,
level load, gameplay, death, and return-to-menu paths. C288 and C290 record
hundreds of millions of in-game JIT block entries agreeing with the test
interpreter while native overrides were active.

Issue #140 fixed four JIT integration defects: translated blocks ran through
host interception points, a JITted thread never yielded the guest lock, the
guest-call stack was shared across threads, and the native-override hand-back
depended on a fixed-depth shadow frame. The current intrusive per-thread stack
has no separate call-context copy or depth cap; `tests/test_jit_intercept.cpp`
locks the override hand-back against deep nesting. The JIT reaches the title
screen and plays the intro reel through native FFmpeg. The native BehavEd
context/scheduler and title timed-event
players complete the verified tutorial control-lock cutscene synchronously,
silently, and without advancing guest frame/time (C274). Callback cleanup and
module-aware override routing are checked by C178 and C209.

The combined Clang/Ninja build links the published x86port revision
`ed67a34f03ce431e364c2a54df8408c1344256cc` (the pinned successor `742fd04`
changes only hardware-oracle tests and their classification); source and linked-binary checks
prove that `x2native` requires `x86port_runtime` and exposes no explicit CPU
interpreter selector or verification mode. The earlier Linux startup refusal
at `PUSHFD` (`9c`, guest `0x103c30d2`) is covered by the shared runtime's new
startup instruction tests; the incoming Mac gameplay observations below are
separate from Linux validation of the combined tree.

Gap: x86port does not yet provide the permitted bounded fallback. If it is
added, the product boundary must prove that only failed/unsupported compilation
or unsafe execution can enter it and that every fallback interval is counted.
The reached startup and scene instructions are now implemented in shared
x86port (both backends; see S014 for the
driven-run evidence on the ARM64 host). The combined Linux launcher clears
the earlier startup refusal; this boot observation is not gameplay evidence. No bounded
representative interactive gameplay case has yet combined native overrides,
nonzero JIT execution, independent
CPU/memory/timing/device comparison, and the declared frame-time budget.
Apple Silicon now uses the real ARM64 JIT. Android still needs independent
host integration, packaging and runtime qualification; the Mac result does
not establish Android support.
Unreached imports remain fail-loud poison thunks; guest exception delivery
and optional COM/system facilities are absent. Guest sockets are host sockets
through the WS2_32 layer; multiplayer itself is S023.

### S003 — reached-path rendering: partial

Observed subset: the live host D3D8 implementation feeds the guest-free SDL_GPU
backend and renders menus, FMVs, levels, skinned characters, UI, and the
measured full game loop. C142 proves non-flat native frames; C170 verifies the
observed fixed-function combiner behavior; C173 verifies the reached VS 1.1
skinning program; and the renderer frontier records zero refused draws on the
measured menu-to-gameplay-to-menu route. C273 proves that a frame without a game
colour clear initializes every untouched logical-backbuffer pixel to opaque
black instead of exposing recycled Metal/Vulkan attachment tiles. Issues #128
and #129 add 24-bit R8G8B8 actor textures and the Dead Zone's animated,
mip-filtered two-stage water material; the latter falsifies C154's earlier
single-stage generalization.

Gap: zero refusals proves reached API coverage, not pixel faithfulness.
Non-zero pixel shaders, unobserved combiner and vertex-shader forms, engine
off-screen render targets, and incomplete specular, spot-cone, and general fog
behavior remain fail-loud or unverified. The D3D8 compatibility
seam also remains beneath most engine rendering.

### S004 — native Alchemy 2D/UI rendering: partial

Observed subset: native prompt SVGs now cross above D3D8. C271 and
[`RE/text.md`](../external/xmen2-decomp/docs/notes/text.md) establish that the port retains the executable's
text layout, brackets `igDxVisualContext::drawNonIndexed`, snapshots Alchemy's
finalized world/view/projection state from the nested context update, and
submits a port-owned RGBA atlas before the stock label. A keyboard binding is
drawn whole from the shared `port-assets` keyboard set: the blank cap as a
stretched three-slice frame and the localized name lettered at run time in the
set's typeface, with no game-font pixel in the key (the stock letters over an
inverted cap vanished on dark panels). Prompt cells are sized from each font's
own capitals. A headless Dead Zone run on 2026-09-23 drew 1,507 whole keys,
lettered `Enter`, and its 1280x720 capture shows the key standing above the
dialog capitals beside `CONTINUE...`. A separate synthetic-pad
run submitted 1,073 pure one-codepoint A icons through 1,073 matching nested
Alchemy finalizers, with zero desync, unavailable-byte, colour, capacity,
transform, cross-context, GPU, or unfinalized-boundary refusals; its capture
shows the native controller icon beside `CONTINUE...`. Issue #120 records the
font-baseline root cause and issue #121 records the pure-glyph finalizer and
atomicity root cause. Issue #184 records why footer prompts drawn by
a later draw lost their art (every quad went out with the first draw's
transform); each finalized draw now takes only the contiguous window of
laid-out strings its glyph count names, and the pause, team and conversation
prompts render for pad and keyboard at 1280x720. Issue #133 traces the retail dialog's untextured selected
row back from D3D8 through its world-matrix ancestry to a title-side linear
scale that crosses zero at high output heights. The scoped extension preserves
the exact retail formula through 800x600 and holds its retail-relative share
above that reference; 800x600, 1280x720, and 3840x2160 cold-plus-warm live cases
each pass 16/16 with row heights of 20.04, 24.04, and 72.14 pixels and the row top within 0.002 of the 800x600 share; issue #185 records the scale-derived translation that had left the 4K row one row below its text (C275).

Native CHud presentation adapters intercept party draw (`0x005a43d0`),
vitals draw (`0x005a3320`), inventory draw (`0x005a5170`), and portrait draw
(`0x005a1ab0`). Within these scoped boundaries, 2D sprite submissions
(`0x0059a140`), 2D text submissions (`0x005f11b0`), and 3D scene node
matrices (`0x00570970`) are transformed into the mobile viewport layout
(`src/presentation/hud_layout.cpp`), relocating vitals and potions to the top-left
and character portraits to the top-right while moving the D-pad cross offscreen.
Single-player portrait positioning is natively owned by
`src/native/hud_portrait_position.cpp` (reproducing `0x005a1650`), verified against
the guest body under `hud.verify`. Output-pixel portrait bounds are published
to touch controls (`set_portraits`), and direct portrait tapping routes through
Win32 mouse translation to the transformed `PORTRAIT_CENTERS` (`0x00a0a0cc`),
selecting the tapped hero through the retail click handler (`0x005f9eb0`).
Port settings provide layout selection (Auto, Retail, Mobile), scale percentages
for vitals, potions, and portraits, and safe edge inset configuration. Asset root
boxes are diffed by code against `src/presentation/hud_geometry.h` across 117
retail PC assets via `tools/hud_geometry.py`.

Gap: this verifies the prompt SVG slice and the native CHud presentation
adapters. Stock ASCII, panels, non-HUD sprites, and other display-list geometry
still submit through the runtime-translated guest engine and D3D8 host. Each
semantic owner must be reverse-engineered, ported, and measured to zero old D3D8
calls before that portion of the seam can be deleted.

### S005 — native audio and SFD movies: verified

Observed capability: the native DirectSound boundary creates, fills,
duplicates, plays, and mixes secondary buffers, while the native FFmpeg-based
SFD bridge preserves the retail `libMovie` scene, image upload, timing, and
callback path. Timed silent runs preserve advancing play cursors without
opening a host playback device.

Evidence: C176 records 1,249,706 non-zero mixed samples from the game path;
C243 records decoded/displayed video and audio frames through the intro; C248
records 4,357 exact decoded-to-padded-to-upload chains and a clean capture of
the formerly corrupted story close-up. Issues #79, #95, and #109 preserve the
resolved backpressure, row-layout, and decoder-drain failures. The released builds, whose FFmpeg leaves the splitting
of packets to the port, play all 14 films since [issue 268](issues/0268-cutscenes-stop-in-the-released-builds.md); C207 owns the
current movie-rendezvous evidence.

### S006 — SDL3 input, assignment, and hotswap: partial

A second player on one machine joins with Start and drives their own hero (a
virtual pad beside the keyboard in `act2/jungle/jungle1`, 2026-12-22). Start on
a controller nobody plays with asks whether it goes on as player 1 or joins,
and Options, Controls, Devices moves each device to a player during play
([plan 266](plans/0266-which-device-plays-for-whom.md)).

Observed subset: keyboard and synthetic SDL3 pads enumerate through the game's
DirectInput 7/8 paths; axes, buttons, triggers, assignments, Start/Pause joins,
late attach, detach, reconnect, post-save-load polling, and active-source
switching have end-to-end evidence. C222 proves full-scale trigger delivery;
C224 proves RT+A reaches a gameplay power; C262 and C264 prove late attach both
before and after loading a save. Hotswap names the game's re-enumeration routine
from declared recovered metadata checked against its observed call site
(issue #173), since XMen2.exe exports nothing. The host also translates SDL pointer events
through an ordered Win32 message queue into the retained Alchemy WndProc,
mapping physical coordinates through inverse aspect fit to the active logical
backbuffer and giving focused retail content one game-drawn cursor. Pure tests
pin the message, mapping, button, coalescing, and cursor-visibility contracts.
Escape is Pause and Back at once on the retail keyboard, which left it dead on
a focused row of the world map and the codex; a native fallback to Back when
the menu's Start does nothing (`menu_start_override.cpp`) is a deliberate delta
from retail. On 2026-10-07 the world map opened from an extraction pad closed with Escape
and the party walked on. The world map's footer
shows one Back and go: retail draws a second Back (`desctext2`), which the
port hides (`world_map_footer_override.cpp`), also a deliberate delta.

Gap: every controller observation on this machine uses the synthetic pad. Real
hardware still must verify hotplug, stable identity, reconnect, assignment, and
full-range inputs; this cannot be promoted from synthetic evidence alone.

### S007 — Xbox defaults and prompt semantics: partial

Observed subset: the recovered Xbox controller assignments are installed
through the retained PC binding machinery, published to the binding banks the
game evaluates, and used by gameplay. The active player's last-used assigned
source selects keyboard or controller prose and prompt art. C187 and C215 pin
the recovered table and bank semantics; C227 proves the evidenced health-pack
mapping; C230 and C237 prove composed keycaps and source-sensitive prompt
selection. The native pixels themselves are covered by S004. Each trigger is a
button of its own, so a light pull registers and both can be held, a deliberate
delta from retail ([issue 219](issues/0219-controller-buttons-could-not-be-rebound.md)).

The pictures are the marks of the controller in use, Xbox, PlayStation, Nintendo or Steam Deck, in Kenney's set or the Outlined
one (`input.button_art`, [plan 306](plans/0306-button-pictures-drawn-by-people.md)). Of two players on one screen with
controllers of two makes, both see the marks of the one named last. The Buttons page draws that make's
whole controller and lights the chosen button on it.

LB uses the energy pack and LT calls the allies, a second delta the user chose ([plan 222](plans/0222-dpad-chords-for-potions-and-call-allies.md)).

Gap: the entire preset and source policy also retain S006's physical-hardware gap.

On a controller X uses, grabs or lifts what is in reach and attacks when there is nothing
(`src/native/use_button_attack.cpp`, plan 0280). The team menu's party opens Details with A (issue 0279).

### S008 — Port settings and bindings in retail Options: partial

Observed subset: Options is one screen of topics and pages (plan #218): Audio,
Video, Camera, HUD, Controls and Gameplay hold the game's settings and the
port's, and Controls leads to the Devices page and to each player's keys (42
rows) and controller buttons. A binding waits for the next press with the
game's input held neutral; Escape cancels, Left restores, Delete unbinds a
key. A player's buttons reach the fighting sets and not the menus: with Jump on
LB in `act2/jungle/jungle1` LB lifts the hero and Y does not. The game's own
settings are saved as they change and Back keeps them. Shown by keyboard,
mouse, virtual controller and touch. The
RmlUi settings overlay, F2, the pause menu's Port Settings row and the touch
gear are deleted. Pure tests cover ownership, migration, source switching,
reconnect, and slot reuse. Resolution
selection now transactionally replaces the active logical D3D colour/depth
targets, updates the D3D8 backbuffer/depth descriptions and viewport, applies
the title's retained display dimensions/aspect/pixel scales and window
geometry, and persists only after all live presentation owners accept the
change; focused tests prove success and each rollback path. The resolution
control is Auto (the default) or a height preset -- 720p, 1080p, 1440p,
2160p -- whose width is derived from the screen's measured pixel aspect ratio
rather than picked from a fixed 16:9 table, so a 16:10 or 21:9 panel gets a
mode that fills it; presets taller than the display are not offered, and 720p
always is. Auto is the window's own pixel size, followed as it changes: a
dragged edge, full screen, display scaling, rotation (`render_size.h`;
`tools/live_case.py native-resolution`).
Where the host's window is the display there is no Window mode row and a
resolution change never resizes the window. Advanced Options is gone. One
owner now answers "display size in pixels" for the ladder, GetDeviceCaps and
the D3D8 legality pass. The visible
800x600 -> 1280x720 case passed 8/8 and directly matched the live menu geometry
against a cold native-widescreen launch, preventing a 4:3 view from being
stretched across the 16:9 target.
Initial device creation also holds the configured mode on both retail branches:
issue #135's repeatable cold-plus-warm 3840x2160 case passed 13/13 checks,
including exact D3D device dimensions, persisted retail Resolution bytes, and
a same-profile warm capture at 3840x2160.

Gap: fullscreen transitions and real-controller identity/hotplug require
hardware/user validation, and Controls has not been driven with a real
controller.

Extraction Revive is an Options row (`gameplay.extraction_revive`: Off, Free
full restore, Paid revive); see S024.

### S009 — direct initialized development boot: partial

Observed subset: `X2_BOOT_MAP=<map>` skips intro presentation and menus while
retaining BehavEd's retail `startFirstMission` party initialization. C223 and
[`RE/boot.md`](../external/xmen2-decomp/docs/notes/boot.md) prove a resolved hero and the formerly suppressed
tutorial conversation on this path.

Gap: this is a development route, not a player-facing Start Game policy. A
normal new-game shortcut still needs explicit difficulty and save-slot policy;
Continue behavior is separately inventoried in S015.

### S010 — performance and load time: partial

Observed subset: frame intervals attribute guest versus host time. The native
movie rendezvous and upload paths have bounded-wait and retained staging fixes
with measured reductions (C207 and C233).

Issue #141 identified per-thunk unwinding of `x86p_jit_engine_run` as a
structural crossing cost. x86port `d5d3b00` added an inline between-blocks
dispatch hook, and xmen2 now services import thunks and override bodies without
unwinding the JIT slice (`x86_engine_dispatch.cpp`, CVar
`jit.inline_dispatch`, default on). On the same driven in-game input path,
host-import share of wall time fell from roughly 62% to 18% and frames rendered
per fixed wall-time window rose roughly 15%. Later targeted unpaced sessions
recorded roughly 60 fps after the native override work (C281-C283), superseding
the earlier roughly 30 fps diagnostic measurement.

Issue #143 adds checked bulk copies for forward, disjoint REP MOVS in the
pinned shared engine. A 100,000-copy 4 KB microbenchmark fell from 9,482.1 to
104.0 ns/copy; 11,247 copy-state checks pass on ARM64 and Rosetta x64. A fresh
tutorial window measured 17.78 ms median over 2,265 frame intervals with zero
JIT refusals in the live run. This measures a faster copy operation and
continued gameplay operation, not a proven whole-game FPS increase.

Issue #183 removed the x87 arithmetic path's memory round trips: on a host
with a real x87 unit the operation is now performed with its operands in
registers whenever the host control word already equals the guest's, which the
new mode census shows is 98.3% of this title's operations (all 98,792,279 of
them at 64-bit precision). `x86p_x87_arith_raw` fell from 15.20% to 4.64% of
the `deadzone-render` case and the case's total cycles from 56.3 G to 50.9 G.
x86port `1c30243`; both arms are held equal over 3,145,728 operand pairs in
value and in status word. The remaining x87 cost is the emission around it --
a register-operand FMUL still makes three indirect calls -- and
`x86p_jit_engine_run` is now the largest single symbol at 21.8%.

Two further fixes on the Dead Zone gameplay route (`deadzone1`, unpaced,
windowless, 3 x 15 s windows after the opening dialog is dismissed): x86port
`08aa4c4` emits the ordinary FLD, FADD/FSUB/FMUL/FDIV and FST/FSTP as host
x87 instructions inside the JIT block, falling back to the helper only for a
stack fault, a differing control word, a zero divisor or an armed census
(48.5 -> 36.2 ms/frame). The per-frame overrides then spent 23% of a frame in
`process_vm_readv`: `x86_peek` is a syscall per read, kept only for signal
handlers, and every ordinary caller now reads through
`guest_memory_try_read` (36.2 -> 28.2 ms/frame, 20.6 -> 35.5 fps overall).
x86port `d7b8719` then lowers 99.3% of Jcc/SETcc conditions onto the host's
own flags instead of calling `x86p_cond`: 5.1% fewer host instructions per
frame (225 -> 213.6 M) but no measurable change in cycles per frame (best
120.4 M before, 120.2 M after, on a shared machine). Translated code is now
67% of cycles and has no single hot spot; `x86p_jit_engine_run` plus the
per-block intercept are about 12.7%, every one of ~290k block dispatches per
frame paying the intercept callback, the cache probe and an indirect call.
Half of the dispatcher's samples were the cache probe missing to memory,
because the 4 MB table's hash gives every hot block its own line; jit-common
`c65a609` asks a 128 KiB direct-mapped front cache first (best 128.2 ->
122.2 M cycles per frame, -4.7%, alternating A/B on the same machine). The
heartbeat's block-cache line shows it answering 97.9% of lookups, so what is
left of dispatch (about 9.7% of cycles) is the crossing itself: the intercept
call and one shared indirect call site for every block. x86port `adb5408`
removes the intercept call from 95.7% of block entries: `x86_engine_jit_run_stop`
declares that the intercept can fire only where the boundary predicate says or
at the run's return address, blocks at boundary addresses are cached guarded,
and host thunks are remembered in the front cache as "ask first" (best 122.0
-> 115.3 M cycles per frame, -5.5%; 209 -> 191 M instructions).
Classifying the samples inside translated code by instruction then found its
largest single cost: every inline x87 result was stored as ten bytes and read
back to compute its tag, a store that cannot forward to the narrower loads,
about a third of translated-code samples. x86port `d5e0533` tags a host
result with FXAM before storing it (best 112.0 -> 103.5 M cycles per frame,
-7.6%, over four alternating pairs), which left FNSTSW's latency as the new
third. Only the FSTENV/FSAVE tag word reads the zero/special class, so x86port
`15fa144` keeps just empty/occupied per register and derives the class when
that word is written, as the hardware does (best 99.9 -> 91.9 M cycles per
frame, -8.0%; 190.6 -> 175.5 M instructions, three alternating pairs).
x86port `37c5014` writes the lazy-flag kind and width with the one 16-bit
store the condition guard loads (that guard fell from 7.4% to 1.1% of
translated-code samples), and `55fae7b` replaces the per-operation FNSTCW
host control-word read with a constant fixed at translation, which the x64
ABI's callee-saved control word makes sound within a run and the engine
re-checks at run entry (best 83.3 -> 78.9 M cycles per frame, -5.3%).
x86port `67807ff` chains translated blocks: each exit keeps an inline cache
of the successor it last left for and jumps into it without returning to the
dispatcher, still honoring the run's stop address and step budget, and any
invalidation unlinks every slot (best 80.0 -> 67.2 M cycles per frame, -16%;
170 -> 150 M instructions, three alternating pairs).
x86port `9e6de9f` keeps consecutive x87 forms' values on the host x87 stack
instead of reloading each operand from the guest register file (the per-form
80-bit reload chain left the profile, about 5% of cycles), and `22c3dfb`
translates FXCH, FCHS, FABS, FCOM/FUCOM, FLDZ/FLD1 and FNSTSW AX inline so
they no longer break that run with a helper call.
x86port `aeec060` translates SHL/SHR/SAR and packed ADDPS/SUBPS/MULPS/DIVPS
inline; the helpers they called (`x86p_alu`, `x86p_flags_set`,
`x86p_flag_cf`, `x86p_simd_mulps`, `x86p_simd_addps`) were 8.3% of the Dead
Zone profile's samples and no longer appear in it.
x86port `9dae483` writes x87 results back lazily: the per-result FLD ST(0) +
80-bit FSTP write-through (about 18% of translated-code samples) became stores
only at pops, flushes and slow paths (7.4%, mostly the pop stores FSAVE
fidelity needs), and the mirror now survives integer instructions that do not
call out.
x86port `c9d20ec` keeps x87 TOP and register occupancy in host registers
across a block's x87 forms, so a stack-fault guard is one TEST instead of a
TOP load, index computation and tag load: the tag-guard compare fell from
12.6% to under 1% of translated-code samples (the remaining `cmp` is the
control-word guard, 3.7%).
x86port `20f66ab` lets an indirect exit (RET, JMP/CALL through a register or
memory) that misses its chain slot probe the block cache's front array and
transfer directly: `x86p_jit_engine_run` fell from 4.5% to 1.8% of samples and
dispatcher lookups from 13.5% to 8.3% of block entries.
The VS 1.1 executor (`src/d3d8/d3d8_vs_execute.cpp`) decodes a program and
its declaration once instead of for every vertex: 7.2% of samples became 3.8%,
bit-identical to the previous executor on the game's skinning shader over 1632
randomized draws. What remains is the arithmetic itself; running the shader on
the GPU is the next lever there.
x86port `4c42121` moves guest XMM registers as whole host registers (MOVAPS,
MOVSS, the half moves, SHUFPS and the bitwise forms had been lane stores whose
next sixteen-byte read could not be store-forwarded). With the VS change, the
fixed profiling route presented 7255 frames where it had presented 6594.
Paced, the frame limiter's busy-wait (`0x00401ff0`) now sleeps through all
but the last millisecond of the frame its last clock read says is left, at the
limiter's own `CALL 0x0055b610` (`src/native/frame_limiter_wait.{c,h}`); the
retail loop still reads the clock and ends the frame. Dead Zone, paced: the
game thread fell from 89% to 79% of a core at an unchanged 16.7 ms median
frame. Scenes lighter than Dead Zone save most of each frame.
x86port `50d6829` caches a block's first three guest registers in host
registers, write-through, so a register one instruction wrote reaches the
next without a store-forwarded load: matched perf-stat runs executed 6.8% more
guest blocks in the same cycles. What remains of translated code is spread over
guest memory loads, x87 and about 400M failed store-to-load forwards per 10 s whose sources a
cycle-skidding sample cannot place; locating them needs precise (IBS)
sampling.

Attributing translated-code samples to guest addresses then named one
function pair as ~38% of them: libIGSg.dll's bounding-box frustum test, the
clip-space box corners (`0x10047570`, ~250 straight-line x87 instructions)
and their clip-code classification (`0x100478e0`). Both are native overrides
now (`src/native/box_cull.{c,h}`, `box_cull_override.cpp`), computed in `x87_real`
in the guest's own operation order and 32-bit spills, and answered natively
at the guest's control word with room on the x87 stack. `x87_real` is `long
double` on an x87 host, where the answer is the guest's bits, and `double` on
the browser, ARM64 and Apple Silicon, where `test_x87_real_double` holds it
within one float ulp of those bits with identical cull verdicts over 50,000
random boxes (and within four ulps for invert); classify's guard-band case is native too.
`sg.box_cull_verify` re-ran the guest body behind 16.8M native answers on
Dead Zone with no difference, and aborted on a build whose spill map rounded
one value too early. Same binary, `sg.box_cull` on against off: unpaced
presents/s 97.5 and 87.9 against 74.4 and 68.9 (+29%), p95 frame 11-13 ms
against 16-17 ms; paced, the game thread fell from 82.5% to about 69% of a
core.
The driver that calls both (0x10047470) runs natively too, one crossing
where there were three: the translated code around its calls was ~5% of JIT
samples and the native driver is 0.35%. Its gate matched 5.2M driver answers;
an extent computed min - max aborted it at the first box.
libIGMath's SSE skinning loops (0x10022df0 weighted blend, 0x10022e80 one
bone per vertex) were ~11.6% of JIT samples, the hottest guest code on the
route. They run natively in the guest's per-lane order with contraction off
(`src/native/skin.{c,h}`, `skin_override.cpp`) at 0.9%; `math.skin_verify`
matched 65,536 calls against the guest body and aborted at the first vertex
of a row-reordered build. Same binary, `math.skin` on against off: unpaced
presents/s 98.0 and 99.6 against 91.4 to 94.8.
igMatrix44f::multiply (libIGMath 0x10019520), ~5.7% of JIT samples, runs
natively in its per-row x87 summation order (`src/native/ig_matrix.{c,h}`)
at 0.4%. `math.matrix_verify` matched 4.2M products against the guest body,
including the in-place path's registers, which it had caught modelled wrong;
a float-precision build aborted it.
igMatrix44f::invert (libIGMath 0x1001b540) with the adjoint and determinant
it calls, ~3.1% of JIT samples, runs natively in their x87 order and float
spills (`src/native/ig_matrix_invert.{c,h}`) at 0.4%. `math.invert_verify`
matched 262,144 inverts against the guest body, the igResult, registers and
x87 status included.
The guest heap (`src/native/guest_heap.cpp`), a first-fit scan from the arena's
base on every malloc and a whole-arena coalescing walk on every free, was then
3.5% of the process's samples on the same route: the game's operator new
reaches it. It keeps segregated free lists with boundary tags now, so both are
constant-time in the common case, and the same route shows it at 0.01%.
Every native override call then found its override by a linear scan of the
override table and walked the module list for a stack-check record nobody had
armed: `x86_native_call_at` was 2.8% of samples. The owned-address hash set
now maps an entry point to its override, the module lookup happens only when
the stack check is armed, and the same route shows it at 0.7%.
The VS 1.1 executor (`src/d3d8/d3d8_vs_execute.cpp`) ran the program a vertex
at a time, re-reading every operand and swizzle per vertex: 4.9% of samples,
all on the game thread. It runs each instruction over a batch of 64 vertices
in a component-major register file now, with a0's rounding cached until a0
is written, and shows at 1.6%. Old and new executors were compared on the same
draws in-game (4.08M vertices, bit-identical; a swizzle mutant was caught).

Level load (Dead Zone from the boot, unpaced, windowless) was one busy
thread for 2.8 s behind "Loading...", two frames of it exactly 702 ms: the
storage-device check (XMen2.exe `0x004aee50`) spins on the game timer for
0.7 s, an Xbox memory-unit settle delay, before asking a PC device manager
whose answers are constants. `src/native/storage_device_check.cpp` runs the
check without the spin (engine `engine_resume`, proved by the engine
selftest and a mutant it caught): the same load shows 1.56 s, and every save,
load and transition check drops 0.7 s. The rest is load work, drawn a
loading frame every 200 ms; `tools/jit_map_profile.py --time` ranks it.

Two host costs showed in the boot profile. Import binding found each export
with a linear `strcmp` walk (7.3% of boot in `strcmp`, 3.2% in
`pe_export_rva`). `src/native/pe_export_search.cpp` binary-searches the sorted
name table instead, and together the two now take under 0.3%. jit-common
scanned every block-table slot on each invalidation, and 461 of them dropped
one block over a boot and load (5-7% of boot). Its region filter (`b93421a`)
skips ranges where no block was ever inserted, and the scan now shows at
0.01%.

**Against the G003 budgets (2026-09-25).** These runs used the reference
system, the paced product and headless Vulkan, while other workloads held the
load average near 7. Each window started from `/performance/reset`.

| scene | frames | mean | p50 | p95 | p99 | max |
|---|---:|---:|---:|---:|---:|---:|
| Dead Zone, walking and attacking by synthetic pad, 60 s | 3,599 | 16.68 | 16.68 | 17.89 | 19.21 | 25.12 |
| main menu, 30 s | 1,798 | 16.67 | 16.68 | 17.68 | 18.61 | 19.51 |

Transitions: the frame between the legal screen and "Loading..." freezes for
630 ms, loading frames are 200 ms apart, and Dead Zone launches 0.66 s after
the loading screen appears. Each switch between opening movies freezes one
frame for 380-390 ms. The next movie's load is 30-40 ms of that (open plus
first frame). The rest was the retail audio fade-out, `FUN_0058fc70(duration)`,
which stood in a 0.16 s busy wait after each step of it. The mixer now plays
the fall on its own and the game stops its sounds at once
(`src/native/sound_fade.cpp`, [issue 277](issues/0277-options-opens-with-a-stall.md)). Headless movie
windows present unthrottled (no vsync), so their frame means are not product
numbers; the windowed swapchain is vsync-paced.

Gap: the gameplay window had no enemies in reach, so heavy combat is
unmeasured against the budget. The runs were headless rather than windowed.
Only the desktop reference system is qualified: macOS ARM64, Android and the
browser have no reference device or budget run (#143, #147, #136 and
S021's issues). Asset I/O within the remaining load work has not been
profiled.

### S011 — oracle and differential RE workflow: partial

Observed subset: the stock PC build runs under Wine/Xvfb as a capturable oracle
(C005); proxy DLL load transparency and `__thiscall` interoperability are
verified; Ghidra exports, runtime missing-target discovery, claims,
instruments, issue catalog, and fail-loud translation checks provide durable
binary and runtime evidence. The oracle cache prevents repeated identical
control runs.

Gap: frame-level A/B is not deterministic across boot-movie timing, and broad
lockstep differential coverage does not exist. Most guest functions execute
through real paths but are not individually compared against the original;
the x87 surface in particular lacks constructed-object differential tests.

### S012 — native overrides and engine replacement: partial

Observed subset: module-qualified runtime overrides retain access to their
original guest bodies through JIT super-calls and A/B checks, and direct and
indirect calls route through the same override table (C209). Native owners now
replace selected boot, input, save, media, UI, and prompt-rendering behavior.
C270 measures the
current engine-to-D3D8 dialect, and S004 proves one semantic rendering slice can
be moved above it without inventing a lowered-D3D classifier. The in-game
cutscene player also ports the BehavEd timed-fiber and title timed-event pumps,
retains their ordinary strict-deadline behavior, and completes only causally
owned work synchronously. The visible-record and camera-only tutorial gates
pass 11/11 and 10/10 with control restored, no guest frame or clock advance,
zero dialogue-presentation leaks, and every reached cutscene-owned DirectSound
start suppressed (C274);
[`RE/cutscene_player.md`](../external/xmen2-decomp/docs/notes/cutscene_player.md) records the binary chain.

Gap: most of the Alchemy renderer and game remain runtime-translated guest code.
Stock 2D, scene traversal, materials, lighting, shadows, render targets, and
their D3D8 call sites must be reverse-engineered and ported subsystem by
subsystem; `src/d3d8/` remains required until its last evidenced caller moves.

### S014 — Apple Silicon macOS native host: partial

Observed subset: the earlier arm64 Mach-O host kept macOS's normal 4 GB
`__PAGEZERO` and translates logical 32-bit guest addresses through a separate
4 GB arena. C272 and issues #10/#123 prove exact Win32 4 KiB mapping state over
Apple Silicon's 16 KiB host protection granule. The normal launcher discovers
Homebrew dependencies and a repository-local game directory; a driven run
cleared all six intro movies, entered playable gameplay, accepted keyboard
input, rendered through SDL_GPU/MoltenVK, and sustained world and shadow draws.

The published JIT build maps all 20 authenticated PC images, clears the
intro movies, presents the main menu and loads the tutorial through the retail
party initializer. Range-based executable-code publication removes quadratic
startup flushing; completed-thread signaling and real finite wait deadlines
remove the post-movie frame stalls. The menu and opening tutorial scene sustain
about 16.7 ms median frame intervals during menu/opening dialogue. A later
20,000-frame driven tutorial run completed dialogue and accepted hero movement,
entering 4,511,598,335 JIT blocks with zero refusals; a reset gameplay window
measured 21.24 ms median and 25.12 ms 95th percentile over 1,073 intervals. The follow-up floating-point store optimization preserves all sixteen
host/guest rounding-mode pairs and removes redundant host rounding transitions
(341 checks on ARM64 and x64); a new gameplay window measured 16.93 ms median
over 1,815 intervals. The shipping selftest reports zero
of 92 failures. Issue [#143](issues/0143-arm64-jit-startup-and-movie-thread-stalls.md)
records the samples, denominators and blind spots.

On 2026-12-23 the published `v0.5.9` app, hidden, stood in Dead Zone 2 at 17.4 ms median and 21.4 ms
99th percentile per frame on an M2; the fight there was not timed.

Gap: representative interactive gameplay and independent stock CPU/memory/
timing conformance are still incomplete. The x87 registers hold the guest's 80 bits on
every host (x86port `a1b2a51`), and `x87.double` computes the Mac's arithmetic as the phones' is; the software transcendental path has tolerance-based tests, not exact x87
exception/precision conformance. Native Windows and physical controller/hotplug
plus clean-machine provisioning retain their separate validation gaps. The
combined dependency pins retain Fedora/Windows migration and CI contracts
alongside the published Mac startup and store-performance changes.

### S019 — shared Alchemy gameplay boundary and MUA adoption: partial

Observed subset: the integrated build resolves one `shared/alchemy` checkout,
links its SDL-free `alchemy::input` target into `x2native`, and keeps x86port as
a separately composed sibling. The title-owned `IgControllerManagerAdapter`
publishes exact button ordinals, pressure, sticks, POV, typed identity, and
stable lifecycle events from the same latched host sample written to retained
DirectInput. Its production comparison detects seeded disagreement, and link,
unit, structure, and execution-boundary binary gates pass. The optional shared SDL
transport remains independent and tested in the shared repository.

Gap: the current ARM64 JIT passes the former startup instruction refusals and
reaches the tutorial with retained DirectInput. Nonzero shipping-path A/B
counts, physical hotplug, and the recovered guest callback sink remain
unverified. Retain
DirectInput until those checks agree. Title action meanings, joining,
assignment, and prompt policy stay here. MUA remains deferred until every X-Men
2 project goal is verified; only then does MUA migrate to the proven shared
engine while preserving its gameplay source.

### S015 — transactional autosave and Continue: verified

Observed capability: a hero stepping onto an
extraction pad (at most once per 10 s) publishes an exact retail autosave, once the player controls a
character, into five rotating slots (`autosave0..4.save`, the lowest empty
else the oldest) without modifying a manual slot, and shows "Saving..." on
screen until the write and "Autosaved" for three seconds after it; persisted Boot Continue
uses the retail mode-3 save-manager/deserializer chain to restore the newest
save's map and party without intro movies, the menu map, or user input. The
retail Load Game screen lists the autosaves, newest first and numbered
"AUTOSAVE 1".., after the manual saves, virtualizing its fixed ten resident
rows without replacing a manual leaf, and opens with only autosaves present;
selecting one retains the retail success acknowledgement.

Evidence: C246 records exact autosave size, unchanged manual-slot size/mtime,
and a second-run retail load; C261 records the 13/13 direct-Continue live case,
including the saved map, resolved player actor, active tutorial conversation,
zero movie opens, and no menu-map open. Issues #99, #113, and #119 preserve the
resolved save-authority, conversation, and first-cutscene boundary defects;
#191 records the Dead Zone autosave taken inside its opening script, whose
Continue restored an invisible party, and the live fixed-build Continue.
Issue #131 records the binary-grounded Load Game projection and its
windowless full-capacity live proof. On 2026-10-21, with only `autosave0.save`
in the profile, main-menu Load Game listed "AUTOSAVE - 00:00 - Jungle Canal
(Normal)" (before the fix: EMSG_NO_DATA_DEVNUM), loading it wrote
`autosave1.save`, and a second run listed both rows; `extraction-free` logged
`succeeded autosave3.save (extraction pad)` and `autosave4.save` on the two pad
entries, and a Continue run's frame showed the "Autosaved" pill.

### S016 — live control and diagnostics: verified

Observed capability: each product run publishes a loopback-only live session
that reports status, exact post-policy DirectInput state, frame timing, save and
subsystem counters, accepts ordered input, records it, and captures the final
composited frame at the render boundary. Refusals distinguish missing mappings,
missing frames, and absent guest polls.

Evidence: `tools/x2ctl.py`, `src/native/live_session.cpp`, and
`src/input/input_record.cpp` own the shipping path; C260 proves a screenshot
completes during a presenting run with no input polls, and issue #115 records
the render-boundary root cause. The controls include deliberately differing
input/frame cases rather than only uniform output.

### S020 — platform-neutral touch play on any touchscreen: partial

Observed capability: the on-screen pad and the mobile HUD placement are decided
by the device the player is touching, never by the platform the binary was
built for. `src/input/touch_source.cpp` classifies each host event into touch /
not-touch — ignoring SDL's `SDL_TOUCH_MOUSEID` synthetic pointer, treating a
resting stick below half of SDL's signed range as no answer, and ignoring every
other device kind rather than counting it as not-touch — and
`touch_runtime_active()` publishes one answer that both the drawn controls
and the HUD relocation read. `input.touch_controls` forces OFF or ALWAYS on
every platform. The title's safe-area-aware action vocabulary, zone routing,
multi-touch capture, cancellation on focus/rotation/lifecycle loss, invisible
relative camera swipe, and retail-click portrait selection are all in the
platform-neutral owners named in `docs/touch-play.md`; nothing is compiled out
anywhere and no source under `src/input/` or `src/presentation/` tests
`__ANDROID__`.

Evidence: `touch_source`, `touch_controls`, `touch_layout` and
`touch_hud_layout` run in the ordinary host suite on every platform, with no
device and no window. The CMake sources list builds all four touch owners
unconditionally into `x2native`, outside the `if(ANDROID)` branches.
The two-thumb layout was inspected in the actual 1280x720 RmlUi/Vulkan game
presentation, and in `docs/screenshots/touch-controls.webp` (v0.5.9). The 2026-09-25
rendering had: A/B/X/Y and Start glyphs in their own circles, and a power button
drawn with the game's icon for the hero's power; the 2026-09-24 observation in
`docs/touch-play.md#power-buttons` saw its hold raise the retail RT ring. Pause leaves the
retail center notification icons unobscured. This verifies presentation, not
physical touchscreen ergonomics or Android performance.

SDL touch-to-mouse synthesis is disabled before event sources are created, so
an overlay action cannot also enter the retail world-click handler; the
portrait-selection path remains an explicit native pointer publication. The
native build and touch regression suite cover this boundary; installed-APK
finger input verification remains open.

A contact reaches the guest by one of two routes, decided by whether a control
is drawn under it. Until 2026-09-22 only the first existed: every contact
before gameplay — the legal splash, the intro movies, the main menu, the load
and save screens, every cutscene — was counted and discarded, because routing
was gated on the gameplay HUD having drawn. With touch-to-mouse synthesis
deliberately off there was no second route either, so a phone player met an
intro no tap could skip and a menu no tap could press, reported from a real
session (issue #179). Those screens are the retail GUI, which takes a mouse,
so a contact with no drawn control under it is now that pointer at its own
position — the route the portrait tap already used. `x2::input::PointerOwner`
is retail's one-button rule, shared by both rather than copied.

Measured on 2026-10-06: a tap
ended the first intro movie 6.5s in having been made at 6.0s, where the
untouched movie runs 10.0s; the census counted the intro tap as the retail
pointer and 0 dropped. A skipped movie
still reports its full 312 decoded frames, so the movie's end is timed from the
log instead.

Every earlier touch measurement had reached gameplay by keyboard first --
`tools/web_touch_play.py` presses Escape and Enter while waiting for the gate
-- so the harness was doing on the player's behalf the one thing the player
could not do. A host with no touchscreen also could not press its own screen;
the control channel now carries a contact through `/touch?x=&y=`, routed by
the runtime's own injector rather than a second copy of the event path.

The web target is now reachable by a finger at all, which it was not. A browser
owns scroll, pinch, long-press and overscroll on any element the page has not
claimed, and the pad lives on the canvas: measured on the shipping page at
390x844, one twelve-step drag up the middle of the canvas — a thumb on the
virtual stick — scrolled the document **551 px** and the application received
nothing (issue #170). `shared/web-port`'s `claimCanvasGestures` now takes those
gestures for the application, and the same probe over the same route reports
**0 px** scrolled with `touch-action` and `user-select` at `none`. The canvas is
also sized with `100dvh` rather than `100vh`, which had put the stick and the
action cluster under the mobile address bar.

The overlay now attaches its own pad. The on-screen controls publish through
the synthetic SDL pad, and nothing attached that pad except the
`X2_VIRTUAL_PAD` diagnostic and the Android bridge setting it by hand — which
was the only reason Android's touch worked and no other platform's did. A
browser run with the overlay live reported 48 contacts, 72 zone actions, **0
published and 36 refused** with "this run has no synthetic pad to press". The
touch runtime attaches the pad on its first publish, the Android special case
is gone, and `tests/test_touch_runtime.cpp` no longer attaches one for itself,
so it proves the product supplies it rather than proving the chain works given
one (issue #171).

A touch on a drawn control reaches the pad in a browser. Measured through the
product's own touch census on the tutorial map at 390x844: 48 contacts, 0
dropped, 62 zone actions, 4 button changes and 32 axis changes published, 0
refused, and the pad claimed for player one — which is what makes the guest
poll it. The census is reported on the periodic heartbeat as well as at an
ending, because a browser tab never exits and so never reaches the end-of-run
roll-call; without it the web product had no account of touch at all.

Reaching that evidence also required the browser to be able to load a map
whose HUD draws. `#test-play` hard-coded `act1/deadzone/deadzone1`, which
draws no retail party HUD (0 visible party draws against the tutorial map's 19
on the same route, on both the native and the browser products), and the
overlay is gated on that HUD, so no browser run could ever show a control.
`--test-map=<path>` makes the route selectable; the default is unchanged
(issue #171).

Off gameplay, touch play draws nothing over the game: every menu, popup and
conversation is laid out for a finger by its own owner (S025).

The stick steers from the thumb, not from the ring. It measured its axes from
the ring's geometric centre, so where the thumb happened to land was itself an
input: measured in the running game with a contact landing 0.45 of a radius
right and 0.5 down, a thumb that had not moved at all published `0.431, 0.479`
-- the character walked off diagonally the moment the screen was touched --
and a full radius of travel upward reached only `-0.479` while still steering
right. Travel is now measured from the contact's own landing point, clamped to
the unit circle rather than per axis, with an 8% dead zone; the same three
probes now read `0.000, 0.000`, `0.000, -1.000` and `-1.000, 0.000`. The knob
is drawn at that deflection instead of dead centre. `tools/live_case.py
stick-travel` is the falsifier, 9 of 9, and it fails three checks against the
old arithmetic; the run publishes the ring and its deflection through the new
`GET /controls` so the case keeps no second copy of the layout (issue #181).
User-reported from their own phone.

A finger now reaches the game itself, and the last link is read out of the
guest rather than inferred. On the Dead Zone route with `input.touch_controls`
at ALWAYS, the `/input` probe reads the game's own DirectInput wrapper:
`joystick answer mask 0x00000001`, and while a contact holds the ATTACK
control, `device 0 block 0x7120c9b8 buttons down: 0(code 0x15)` — the guest's
own device state, one link before its binding table reads it. Held four
seconds on the stick at full deflection, the hero walks out of the clearing
and the camera follows; released, the block reads `none of 32`. The stick's
own arithmetic, driven through `/touch` on the published ring: landing
off-centre publishes `0.000, 0.000`, a radius of travel up publishes
`0.000, -1.000`, a radius right `1.000, 0.000`, and the corner of the box
`0.707, -0.707` rather than 1 in both.

The same run measured what issue #173 cost, before it was resolved, when the
pad is late. In AUTO on
a host reporting no touch device, `prepare_for_host` attaches nothing, so the
pad arrives with the first contact — after the guest has enumerated — and the
probe reads `joystick answer mask 0x00000000`, "NO joystick device answered
this frame, so every pad binding reads 0 by construction", while the census
cheerfully reports 12 axis changes published and 0 refused. Both halves are
true and only the pair says anything: publication is not delivery.

Gap: no run on a real desktop touchscreen (Windows tablet, Linux 2-in-1) has
been recorded, so "played by touch on a desktop" is not yet a claim this
repository can make — only "the path is platform-neutral by construction and
unit-verified". Measured phone evidence remains S018's gate. The browser safe
area is still the whole canvas: `SDL_GetWindowSafeArea` falls back to the window because SDL's
Emscripten backend never set the insets, so a control against the edge can sit
under a notch or the home indicator. SDL fork `70f8057` addresses it and is
deliberately not pinned, because no browser available here can emulate a
non-zero inset and a run of all zeroes cannot tell a correct reader from a
broken one (issue #170).

On the API 35 x86_64 emulator a tap now reaches the game: one `input tap` on
the tutorial's CONTINUE advanced its dialogue as the retail GUI pointer. The run
used to wedge before any touch could be pumped (issue #172): the emulator's
Bionic `long double` is binary128, and x86port's x64 x87 slow paths read their
host-widened ext80 memory operands as that format, so a Cg table constructor
computed a hash step of zero. x86port `80e454a` fixed it and gates that layout
in CI.

Reading any of that on Android required fixing the heartbeat first. Its
subsystem roll-call — touch census, pad, control channel, guest clock — sat
after a `continue` taken whenever crossings were unchanged, so a stalled run,
the case whose accounts matter most, printed none of them: `grep -c "[touch]"`
over a full logcat returned **0**. The roll-call now runs before any branch
that can end the beat early, and the same `continue` had been suppressing the
boundary-ring dump, whose tail is what identified the spin. The frozen-crossing
line also asserted a cause it had not observed ("blocked inside host code or
stopped, not looping") while the engine's own counter showed it looping; it now
names all three possibilities and points at the block-entry line that
discriminates them.

A touch press now reaches the game itself, which it never had. The overlay
published to the pad, player one was claimed, and the game read a button from
that pad **0 times** — because the guest enumerates game controllers once,
about two seconds after the window exists, and a pad attached on the first
finger can only ever be later than that. The port cannot make it enumerate
again: that path resolves the game's own re-enumeration routine through the PE
export table, and XMen2.exe exports nothing, so controller hotswap has been
dead since the generated corpus and its symbol table were retired (issue #173, claims
C161 and C262 falsified). `x2::input::touch_pad` now attaches the overlay's pad
when the window arrives, before the enumeration, for any host that reports a
touch device or whose setting forces the controls on. Measured by
`tools/live_case.py touch-pad`, 7/7: the game is offered the pad by its own
enumeration, reads a button from it 27,700 times with 43 coming back DOWN, and
the presented frame moves by 9.2 under a Start press. Issue #173 has since
restored hotswap itself, so a controller plugged in mid-game is admitted by
the game's own enumeration again (`pad-late` 8/8, `pad-persisted` 9/9).

In a browser the same press was still never read DOWN — 167,890 guest reads,
none of them pressed, with the overlay reporting the gamepad DOWN at the
moment it published. A browser delivers finger down and finger up in one pump
and the guest polls between pumps, so the press existed for about a
millisecond. Two causes, both fixed. The virtual pad now holds a press until a
reader has actually seen it, bounded at 0.30 s, and releases it on the first
poll after that; a withdrawn (cancelled) contact still releases immediately,
because nothing is owed to a press the player took back. And the diagnostic
that prints what is held was reading the pad through the counted entry points,
so the probe's own reads made the press look already seen and it was dropped
straight away: `dinput_pad_button_uncounted` and `dinput_pad_axis_uncounted`
now serve every diagnostic, and "the game read a button N time(s)" means the
game. `tests/test_touch_runtime` covers both, and the probe check was shown to
fail (`buttons bitmap 0`) when pointed at the counted read.

The pad sampler moved out of the inventory: `dinput_pad.cpp` (397 lines) owns
when a device exists, `dinput_pad_sample.cpp` owns what the guest reads out of
one, and they meet at `dinput_pad_handle`, which distinguishes an empty slot
from a device SDL gave no handle for — two different defects that used to
return the same "not pressed" silently.

A touch press now reaches the guest in a browser too. It never had: the
overlay publishes through an SDL virtual joystick, SDL announces every button
it sets as an ordinary joystick and gamepad event, and the input-source owner
read those as a controller arriving -- so it flipped away from touch and
cancelled every held zone about a millisecond after the press was made. Every
run had said so in its own beat, `source says not touch` printed beside
arriving contacts, while the counter next to it claimed cancellations for "a
lost window, rotation or layout change", three causes it had never observed.
The pad owner now tells the source owner which joystick id is the port's own,
the same way the SDL_TOUCH_MOUSEID checks already handled the synthetic mouse
events a touchscreen produces, and the four cancellation causes are counted
apart. Measured in `scratch/web/wasmgoal/verify18`: 30 of 31,840 guest reads
came back DOWN and 14 axis reads off centre, against 0 of 167,890 before; the
first press was held across 20 reads, 2 of which saw it down.

Three defects were fixed on the way and are covered by
`tests/test_touch_runtime` (44 checks) and `tests/test_touch_source` (18): the
diagnostic probe's reads counted as the game's, a deferred release that landed
was never latched into SDL, and a press waiting for its reader was released on
the read of a different button.

Gap: no run on a real desktop touchscreen or an Android device; the API 35
emulator's tap reached the GUI pointer, and the touch overlay was not
exercised there. A press on "start" is still reported as taken back; opening
the pause menu hides the overlay, so that may be correct, and the new
per-cause counts will say.

### S021 — web (WASM + PWA) product with browser-side install: partial

A browser without a WebGPU adapter is refused at setup by name ("does not
provide a WebGPU adapter"), and a failure the game reports through a message
box reaches the page as a real dialog instead of trapping the guest worker
(#160, SDL fork eaab1e2).

Every browser measurement this port had made was headless Chrome, and the first
Firefox-family report was a black screen: Zen 1.22.2b (Firefox 156) with WebGPU
enabled never opened the setup page at all. Reproduced headless over Marionette
(`tools/marionette_client.py`) and measured in the page: `getDirectory()` and
`persisted()` answer at once, and `navigator.storage.persist()` never settles,
because it is a permission request Firefox holds until a player answers a prompt
they are never shown. `persistentStorage()` awaited it, so the application stood
still on its first status line with every button disabled (issue #175). Fixed in
`shared/web-port` c1bff1c, pinned here: the module reports `persisted()` and
hands the pending request back so the note can improve later. Verified in
headless Zen against the rendered release served WITHOUT isolation headers, the
Pages condition, so the service worker supplies them: `crossOriginIsolated=true`
and the page reaches "Choose your game ZIP or play the installation saved on
this device." on three consecutive loads. Firefox-family GAMEPLAY remains
unverified.

The browser artifact loads and rejects a malformed ZIP through its native
installer. Source run `35476098695` built the asset-free package at `8e0cabb`, which is what the live route now serves;
the central Pages route at `https://someoneisworking.github.io/xmen2/` serves
releases with `publication.json` source provenance. WebLua verified the central
setup page with `crossOriginIsolated=true`, a WASM runtime, a canvas, and no
failed network requests. Its opt-in GPU mode now obtains a WebGPU adapter.
WebLua `f031b16` keeps its isolated Chrome profile on disk-backed storage.
Pinned Lucent `f592a5c` buffers ordinary ZIP central directories and extracts
into an unpublished tree with expanded-byte progress, avoiding the duplicate
decompression pass. A complete 1.61 GiB, 13,382-entry PC-install ZIP copied
into browser-private storage, extracted to 100%, passed the title validator,
and published `/opfs/install.ready`. A fresh page reopened that saved install
without importing again. The game then loaded the actual PE images and executed
guest blocks through the WASM JIT. A previous font-loader failure came from
passing one host pointer to `fread` across separately allocated guest pages;
title-owned `guest_file_io` now copies through the guest-memory model. The
maintained SDL WebGPU fork now releases cancelled command buffers instead of
asserting. A later Dead Zone test reached the retail `startFirstMission` boot
hook and emitted 78 frames over roughly four minutes, but the canvas remained
black and frame times stayed unplayable. A 2,048-module trial was read as
raising renderer memory above 1 GiB and the pinned runtime kept its
1,024-module cap; **that reading was wrong, and the cap was the browser's
single largest CPU cost** (issue #153). Measured in Chrome 128, a live module
shaped like a real translated block -- 1,569 bytes, a shared memory and twelve
function imports -- costs 3.2 KB and 13.7 us, so 8,192 of them is 26 MB, not a
gigabyte. The cap was fixed inside x86port while the engine was being asked for
an 8,192-block cache, so seven eighths of that cache could never hold anything
and the Dead Zone route retranslated 7,244 blocks per second forever; a CPU
profile put 42.7% of the busy worker in `new WebAssembly.Module`/`Instance` and
9.8% more in the invalidation those evictions drive. x86port `059244c` makes
the cap the cache size the caller asked for. Re-measured on the same route with
the same page command line: **steady-state translations fell from 5,106/s to
0/s, live module bytes rose from 1.6 MB to 11.2 MB, and guest block entries
rose from 124,447/s to 4,308,000/s** -- which also retires #149's reading that
the browser JIT "executes 21-27x slower than native", taken when the browser
measured 0.74M blocks/s. Frame progress did **not** follow that fix: the
re-measured run held at 10 presents while executing 4.3M blocks/s. What held it
was every WebGPU wait in the SDL fork polling `wgpuInstanceWaitAny` with a zero
timeout — the one form of that call which never reaches JavaScript, so the
future it waited on could not settle during the call and the wait could only
end by luck (issue #154). SDL `89951aff5`, pinned through web-port `4407360`,
creates the instance with `TimedWaitAny` and gives the waits a real timeout, so
they unwind through Asyncify and resume with an answer. Re-measured on the same
route: **presents went from a wedge at 10 to 252 in under three minutes, draws
from frozen at 121 to 44,746, and `emscripten_futex_wait` left the profile
entirely**. `--vk-selftest`, which had hung for 17 hours after logging
"swapchain claimed on window", now runs the battery to a verdict. Browser
playability remains unproven, but two more costs have since been removed from
the route. The first was the port's own stall diagnostic: `x86_ring_dump` bound
its loop to the live crossing counter, which the guest keeps incrementing from
its own worker in the browser, so one call never returned and streamed about
6,000 blocking console posts a second on the thread that had to reach `Present`
— the stall it reported became permanent because it reported it (issue #155).
The second was path resolution: every guest open enumerated every directory on
its path, once per component, and in WASMFS each enumeration is a cross-thread
round trip, so one `fopen` cost 23.3 ms (issue #156). `src/native/host_dir_cache.cpp`
keeps one listing per directory with an explicit invalidation contract on every
creating, removing and renaming site. Re-measured on the same route with the
same page command line: **console output fell from 117,318 lines in 20 s to
9,551 in 300 s, `fopen` from 513.4 ms in 22 calls to 58.1 ms in 56 calls, and
the wall-time split inverted from host imports 52% / guest bodies 48% to host
imports 16% / guest bodies 84%**. What bounds the browser now is guest
execution alone: about 2.2 presents per second, with host draw at 3.9 ms and
host upload at 0.47 ms per frame, 283 million block entries over 300 s against
347,371 translated blocks, and `0 of 276,933 condition(s) lowered inline` on the
WASM backend. A profile of the guest worker alone — 98.6% of it working — says
what that execution is actually spending itself on, and it is not the guest's
code: **`x86p_sparse_span_access` is 38.61% of that worker and guest memory
access totals about 62%, against 5.29% in translated guest blocks** (issue
#157). In the browser `X86pMem` uses x86port's sparse mode, so every guest load
and store is a host import call that binary-searches a sorted mapping array,
and a checked access does it twice. The desktop has none of this: it reserves
one 4 GiB arena and a guest address is a host address plus a constant. The
named fix is a flat guest window in the WASM linear memory with a page-permission
table, so an access becomes two memory loads instead of two calls and two
searches; the footprint fits, at 1.88 GiB against a configured 4 GiB maximum.
**That fix is built and measured.** x86port `035e2f7` gives `X86pMem` an
optional byte-per-page permission table for the contiguous mode and emits the
check inline — a bounds compare, one `i32.load8_u` of the permission byte (two
when the access straddles a page), the base add, and a direct wasm load — with
the sparse mode and the desktop path untouched; `test_memory_perms` (23 checks)
and `test_wasm_perms` (9, every one through `x86p_jit_engine_run`, so the
emitted guard is what answers) fail when the guard or its second page load is
deleted. `src/native/guest_memory.cpp` is now the single owner for every host and
`guest_memory_sparse.c` is gone: on a host with no VM it holds one `calloc`ed
window over the packed layout in the new `src/native/guest_layout.h` — one
authority for the image, the relocated modules, the guest reservations, the
runtime heap and the file-view arena, which had been chosen separately and
overlapped, the module scan running through both the reservation and view
arenas — and projects the Win32 page table it already kept into the permission
bytes x86port reads. `tests/test_guest_memory_window.cpp` proves that owner on the
desktop with `X2_GUEST_ARENA_WINDOW=1` (43 checks, including that a released and
remapped page reads zero rather than what the previous mapping left, and that a
decommit and a recommit each reach the execution owner). Re-measured on the Dead
Zone route with the same page command line: **`x86p_sparse_span_access` is absent
from the guest-worker profile entirely, and guest memory access is about 5% of
that worker against 62%**; the route reaches 50 presents at 41 s rather than
111 s, 200 at 106 s rather than 206 s and 800 at 241 s rather than 456 s, its
fastest frame falls from 160.0 ms to 16.8 ms, and steady-state translation
falls from about 6,000 blocks per second eleven minutes in to a few hundred.
What bounds the browser now is translation itself: `WebAssembly.Module` /
`Instance` construction at about 33% of the guest worker and invalidation at
about 17% — but that profile was taken while the map was LOADING, and the
heartbeat's new invalidation counters found both the cause and the correction.
The JIT's 8,192-block code arena was smaller than the game's working set, so it
evicted a block for almost every one it translated: 654,779 blocks translated
over 452 seconds to hold 8,192, only 500 of those drops asked for by this port
and the rest the engine reclaiming its own arena (issue #161). Running with the
caps set past any plausible requirement measured the real working set at
**61,200 blocks and 98 MB**, reached in 75 seconds, with zero evictions — so
the browser's defaults are now that measurement plus a margin, 65,536 blocks
and 128 MB. It was read as worth about **10% more frames**, not the doubling
the loading profile implied — a figure since retired by the noise result
below, though the much faster load it also buys is not in doubt; at steady state the old arena was
translating about 1,000 blocks a second, not 3,000.

**It also moved the bottleneck rather than removing it.** With translation
quiescent the busy worker reports `x86port JIT translation` and
`wasm compile/instantiate` at 0.00% each, the game's own translated code at
12%, and **x87 emulation at about 47%** — WebAssembly has no 80-bit float, so
x86port carries an extended-precision softfloat, and that is now the largest
single cost in the browser (issue #162). The obvious fix for that — Win32 sets
x87 precision control to 53 bits, so stop computing 80-bit results the guest
has not asked for — is **dead, and was killed before any code was written**:
counted over 100,000,000 arithmetic operations of the `deadzone-render` case,
the guest asks for extended precision on 100.0% of them. The count is trusted
because the rounding field moved while the precision field did not (1.65% of
operations run at round-toward-zero, which is the guest's own `FLDCW` reaching
`f->control`), so a constant default being echoed back is excluded. What the
47% is actually spent on is moving values, not computing them: ext80 arithmetic
proper is 4.9% of the worker and the plumbing around it about 40%. Two causes,
both bit-identical to fix. One is now fixed: every bulk guest access walked the
permission structure twice, once to prove the whole range accessible and again
to copy it, where a span covering the whole range is itself the proof. x86port
`2ab56b4` gives the memory owner that fast path, so `x86p_x87_read_value` fell
from 13.59% of the guest worker to 10.95% and `backing_span` from 5.66% to
3.50%. **No frame figure is claimed for it**, and the reason is a result in its
own right: a third run of the same route, on that build plus an unrelated
change the profile puts at 0.3%, went 6.75, 6.73, 6.35, 6.76 and 5.49
presents/s across its five age windows — a spread inside one run three times
larger than the difference between the builds being compared. One
wall-clock-paced run of this route cannot resolve a change of this size, which
retires the earlier "10% more frames" and "6.7% more frames" readings alike;
profile shares are what this evidence supports. The other is that the
x87 register file holds binary128 while arithmetic is ext80, so every operation
widens both operands, computes, narrows and reclassifies; fixing it means
changing x86port's numeric type across about 170 uses in 23 files and all three
JIT backends, which is recorded in #162 rather than started from a profile.
Separately, `guest_clock_ns()` — which `guest_clock.h` names as the one source
of guest-visible time — **had no callers at all**, while QueryPerformanceCounter
on both the import and the JIT fast path, and GetTickCount, each read
CLOCK_MONOTONIC privately and so ignored the idle skew an unbounded run
applies; QPC also pumped the multimedia timers, which read the clock a second
time (issue #163). All three now take one reading from the owner and pass that
instant to the pump; `tests/test_guest_clock.cpp` fails on a skew-blind clock
with "the five-second skip moved the counter by 110 ns". Its browser effect is
measured and small: `_emscripten_get_now` 4.19% to 3.88%, so the pump's second
reading was a minority of the clock cost and the rest is the guest's own call
rate. The correctness half is why it stays.

Most of that guest call rate was not the guest's. Every host crossing stamps
the thread's last crossing for the wedge reports, and the stamp's "coarse"
clock was a full `performance.now()` in the browser, which has no
`CLOCK_MONOTONIC_COARSE`: 75% of the worker's clock samples. The stamp now
reuses the last precise reading any thread took (`guest_clock.cpp`), and on
the same route `_emscripten_get_now` fell from 5.84% to 1.59% of the guest
worker, with JS glue from 15.9% to 10.5%.

**Browser blocks chain to their successors** (x86port `c808952`). The wasm
backend returned every block exit to `x86p_jit_engine_run`, 17.6% of the
guest worker on `#test-play`. A block end now checks its chain slot and calls
the linked block through `x86p_wasm_chain_call`, up to 256 transfers per
dispatch. On the same route the dispatcher fell to 5.5%, plus 4.6% in the
transfer helper. The first attempt imported the host's function table into
every block module instead, and Chrome's renderer ran out of memory in
`WasmDispatchTable::Grow` seconds into the title: V8 regrows each importing
instance's dispatch table whenever the table grows.

**Chained transfers are tail calls, and RETs chain** (x86port `cb5a537`). A
computed exit (RET, indirect JMP/CALL) that misses its slot now probes the block
cache's front array. With ordinary calls, each transfer held two frames, and the
guest worker overflowed its stack ("Maximum call stack size exceeded") once RETs
chained. Blocks now `return_call` a one-function trampoline module, which
`return_call_indirect`s the target, so a chain of any length runs in constant
stack and the per-dispatch cap is gone. The trampoline cannot live in the main
module: Binaryen's asyncify refuses any function that holds a tail call. On
`#test-play` (10,101,790-byte wasm, 25 s profile), the dispatcher is 3.5% of the
guest worker, down from 5.5%, and the transfer helper no longer appears.
Gameplay presents about 173 times per 5 s.

**Browser x87 arithmetic runs in binary64, inside the block** (x86port
`a79c395`, `x87.double`). On hosts with no x87 unit (the browser, ARM64 Linux
and Android), `x86_engine_x87_precision_attach` selects binary64 x87
arithmetic, the precision Apple Silicon already runs at. `x87.double=0` turns
it off. The wasm backend computes FADD/FSUB/FMUL/FDIV in the block itself, and
the exact helper answers everything the arm refuses. On `#test-play`
(10,118,517-byte wasm, 25 s profile), the four x87 arithmetic helpers leave the
guest worker's top 30; together they were about 6.9%. Translated blocks rise
from 35% to 41% of the worker and port native code falls from 25% to 18%.

**A guest call crosses into JavaScript only when its guest takes a setjmp.**
Emscripten routes every call out of a function that holds `setjmp` through a
JavaScript `invoke_*` wrapper, and `engine_call` held the one that
`_setjmp3` needs around its whole run loop. The loop is now in `run_guest`,
which holds none, and `run_setjmps` holds the setjmp and is entered only after a
guest reaches `_setjmp3`. On `#test-play` (10,114,051-byte wasm, 25 s profile)
`imports.<computed>` falls from 2,251 to 844 samples, and none of what remains
comes from a guest call. `wasm-to-js` falls from 1,413 to 618, and JS glue from
12.8% to 9.3% of the guest worker.

**The renderer's per-draw clock is opt-in** (`gpu.host_timing`, off). Every
draw and upload read the clock two or three times, which in the browser is a
call into JavaScript's `performance.now()`. The same `#test-play` profile
(10,116,652-byte wasm) takes `_emscripten_get_now` from 1,683 samples to 301,
none of them from `gpu_draw`, and JS glue from 9.3% to 7.3%. The heartbeat,
slow-frame and shutdown reports say the host share was not timed, and the flag
brings the timing back.

**The browser canvas went black again, and is fixed again** (issue #186).
Keeping fragment samplers across a pipeline change (`c804823`) is correct on
every SDL_GPU backend except WebGPU. There, a pipeline bind cleared the pass's
bindings, and the bind-group cache ignored the layout, so every frame's command
buffer was rejected. Fixed in `SomeoneIsWorking/SDL` `a42df2278`, pinned
through `shared/web-port` `f9202b0`. The same range sets only the bind groups a
draw changed. SDL's log now goes through the port's logger, which is why the
error can now be seen at all.
On `#test-play` (10,114,411-byte wasm) the canvas reads mean 32.5, 91%
non-black, with 0 uncaptured errors, against 0 and 121 at the previous pin.
`HashBindGroupKey` and the stderr path leave the profile's top 30, and JS glue
falls from 7.3% to 4.6% of the guest worker.

**A browser frame writes each uniform buffer once** (SDL `a36f1ff99`,
web-port `865d0c4`). SDL's WebGPU backend malloc'd a copy of every uniform
push and issued one queue write per push at submit, each a crossing into
JavaScript. It now keeps one staging copy per uniform buffer per command
buffer. On `#test-play` (10,115,182-byte wasm) `writeBuffer` falls from 1,825
samples to 679, and `malloc` leaves the guest worker's top 30. The canvas
still reads 91% non-black, with no uncaptured errors.

**Binary64 x87 units answer FSQRT and the trig functions in binary64**
(x86port `c509120`). They still went through the 128-bit softfloat, where
FSINCOS alone put `f128_mulAdd` at about 0.5% of the guest worker. They now use
the host's libm, under the arithmetic's control-word rules. Anything the libm
path refuses is left to the exact form: a negative square root, a trig argument
at or beyond 2^63, an empty operand, or a push onto a full stack. On
`#test-play` (10,116,562-byte wasm, 15 s profile), `f128_mulAdd` no longer
appears, and `sin`, `cos`, `atan2` and `__rem_pio2` together are 0.08% of the
non-idle samples. The canvas reads 98% non-black with no uncaptured errors.

**Browser blocks compute their own flag work** (x86port `c410e64`,
`6ba57c8`, `282d478`). There were three changes:

- The wasm backend no longer derives the dead `carry_in` before ADD, SUB,
  CMP and the logic ops, a rule the x64 and arm64 backends already applied.
- NEG, INC, DEC and SHL/SHR/SAR by an immediate count now run in the block.
- CF after an unknown predecessor is dispatched on the recorded kind instead
  of calling `x86p_flag_cf`.

On `#test-play` (10,119,323-byte wasm, 15 s profile of the guest worker),
`x86p_flag_cf` falls from 1,517 samples to 43, `x86p_alu_unary` from about
509 to 0, and `x86p_alu` from 363 to 111. Translated blocks rise from 50.3% to
52.8% of the worker. The canvas reads 98% non-black with no uncaptured errors.

**Mapping a browser staging page no longer clears it** (SDL `81ae4a8`,
web-port `1e3fccd`). The staging ring cycles each page on its first write of a
frame. SDL's WebGPU backend answered that with a memset of the whole 4 MiB
page, and switched the page to a GPU buffer nothing used. Its uploads copy out
of that memory when they are recorded, so neither step protected anything. On
`#test-play` (10,119,389-byte wasm) `WEBGPU_MapTransferBuffer` falls from 727
samples to 4. The canvas still reads 98% non-black with no uncaptured errors.

**The browser build uses WebAssembly SIMD and drops Emscripten assertions.**
Nothing in the web build passed `-msimd128`, so no host loop could be
vectorised. The VS 1.1 executor's 64-lane rows, for one, ran a float at a time.
The link also carried `-sASSERTIONS=1`, which puts checks into the JS glue
that every WebGPU call crosses. On `#test-play`, one run each on otherwise
identical builds (10,134,612 against 10,007,758 bytes):

- `d3d8_vs_execute` cost falls from 958 samples at about 96K shaded vertices
  per second to 602 samples at about 108K, 45% less per vertex.
- JS glue falls from 2,700 samples to 1,967.
- Presents rise from about 40 to about 45 a second.

The canvas reads 98.2% non-black with no uncaptured errors. The heartbeat now
carries the executor's draws and vertices (`d3d8_vs_beat_report`), which is
the denominator for these per-vertex figures.

**A loop back to its own block stays chained** (x86port `0a6a83c`). The
engine refused to link an exit to the block that took it, so every guest loop
of one block went through the dispatcher on each iteration: about 1.7% of
block entries in the browser, roughly 5,000 per frame. Nothing needed the
refusal; a self-link has the same stop, budget and invalidation as any other.
On `#test-play` (10,134,398-byte wasm, 90 s) dispatcher re-entries fall to
0.1% of block entries and chained exits carry 97.9%. `run_guest` falls from
3.96% to 3.56% of the busiest worker's samples and presents rise from about
40-44 a second to 44-51. The canvas reads 98.2% non-black with no uncaptured
errors.

**A block calls a block of its own shared module directly** (x86port
`1b9acfd`). Every chained transfer went through the trampoline module, a call
into another instance and an indirect call out of it. An exit to a block
compacted into the same module now tail-calls it there when its slot names
that block's entry. On `#test-play` (10,069,642-byte wasm) 41,320 exits are
direct (`JIT modules` heartbeat line), and the trampoline falls from 4.3% to
3.2% of the busiest worker's samples. The canvas reads 98.2% non-black with no
uncaptured errors.

**VS 1.1 runs on the GPU** (issue #187). A programmable draw used to run the
guest's program on the CPU into a buffer made, uploaded and destroyed for that
draw. The device now packs each decoded program once (`d3d8_vs_gpu.cpp`); the
draw binds the guest's own vertex buffer and pushes the program and constant
file to `vs11_program.glsl`, an interpreter that the scene and shadow vertex
shaders share. A program with an input past v15 or a SHORT input keeps the
CPU executor. The executor is the reference: `--d3d8-selftest` draws one
program both ways and needs identical pixels (ten shader mutants caught), and
`--vk-selftest` needs a programmable shadow caster to match a fixed one. On
`#test-play` (10,068,268-byte wasm, 90 s) the game's 20,118 programmable draws
all ran on the GPU, none on the executor. `d3d8_vs_execute` went from 602
samples to none, and `d3d8_build_draw_impl` from 1.6% of the worker to 0.87%.
Presents stay at about 43 a second, a scene-dependent figure. The canvas reads
98.2% non-black, skinned characters draw correctly, and there are no
uncaptured errors.

**About a tenth of what is left belongs to V8's tiering, which a page cannot
set.** Same 10,069,732-byte wasm, `#test-play`, 240 s each, and the busiest
worker is fully busy in both runs. Default Chrome holds a steady 53.1 presents
a second. Chrome with `--js-flags=--no-liftoff` (WebLua `-js-flags`) holds
59.0, with a longer load. Per presented frame the worker spends about 8% fewer
samples, spread evenly over the translated blocks and the port's own code,
so no single function holds it. The 1,911 shared modules are stable after
load, so no module restarts in V8's baseline tier. V8 tiers a function up after
about 13 MB of its code has executed (`--wasm-tiering-budget`), and code that
runs often but not that often stays in the baseline tier. The only settings
are engine flags (`--wasm-tiering-budget`,
`--experimental-wasm-compilation-hints`), and a player's browser runs with
the defaults.

**Browser blocks call overrides and thunks in place** (x86port `614cd72`,
`9aaa4bd`). The wasm backend had no leaves, so every CALL to a leaf override
or leaf-safe thunk left the block for the dispatcher: about 24,000 hand-backs
per frame against the native product's 1,700. Blocks now call the leaf
through one import and return through a chained exit. A CALL through a
register or memory uses its leaf site. On `#test-play` (10,134,896-byte
wasm, 90 s) hand-backs fall from 5.1% of block entries to 1.0%, about 1,800
per frame. On the busiest worker, translated blocks rise from 57.4% to 58.4%
of samples and `run_guest` falls from 6.07% to 3.96%. The engine run,
dispatch and fast-path samples fall from 970 to 344. The canvas reads 98.2%
non-black with no uncaptured errors.

**Zeros and float comparisons stay in the browser's blocks** (x86port
`2a93160`, `0457417`). A census of the x87 helpers over 90 s of the Dead Zone
found that the inline FLD and FST forms refused signed zeros: 45.4M loads and
24.6M stores of ±0.0 still crossed to C. FCOM of a float operand had no inline
form at all, so 28.5M comparisons crossed too. The emitted load and store now
answer zeros, and FCOM/FCOMP m32/m64 now order two normals or zeros in the
block. On `#test-play` (10,129,302-byte wasm) the seven x87 helper leaves fall
from about 1,450 samples to 205 on the busiest worker. The canvas still reads
98.2% non-black with no uncaptured errors. `JIT x87 compares:` in the engine
report gives the inline share.

**The x87-order overrides now answer in the browser** (#165). They were
gated on an x87 host, so wasm ran the frustum test, matrix multiply and
invert as translated x87. With `x87_real` a double there, the same wasm
(10,088,465 bytes, `#test-play`, 150 s) presents 105-121 times per 5 s with
the overrides against 51-58 with `sg.box_cull=0`, and the culling cluster's
share of block entries falls from 20.5% to 9.3%. The rest of that 9.3% is
`igFrustCullNode` and its child dispatch (`0x0485b0`, `0x0484c0`), which are
not overridden. The frame-rate readings below predate this change.

**None of this is the frame rate.** The route presents **11.552 +/- 0.011 per
second**, measured over 1042 presents in a 90.2 s plateau at load average 5.0;
`tools/web_presents.py` reports that steady rate because a per-heartbeat one
quantises at 1.75% on this route and cannot resolve the changes now being made.
A later run on the inline-condition build read **11.840 +/- 0.040** over a 25 s
plateau — at load average 4.27, which is enough of a difference on its own that
the two are not comparable. It is recorded because it is the current reading,
not as a gain.

**The guest worker is not all of the frame.** Arming the heartbeat's time probe
on the same route (`--set hotep=64`) attributes 779 ms of host import stubs and
949 ms of dispatched native bodies per 5 s interval; translated blocks running
inside `x86p_jit_engine_run` are in neither span, and are most of the rest. Of
the import half, **`DrawIndexedPrimitive` is 46%** — 362 ms per interval, 6.8 ms
of a 94 ms frame, agreeing with the renderer's own "host draw 6.59 ms/frame".
The import the run crosses into most, `_ftol` at 73.6% of all crossings, is
6.5% of import time: #169 records why the count ranking is not the time ranking.
The draw's flat time is its share of a saturated worker: 8.1% of that worker's
samples, spread across per-draw work. The worker's largest wait, `GetCursorPos`
proxied to the browser's main thread, now answers from the pump's own cursor
state, taking the worker's futex share from 10.0% to 0.7%.

The guest worker's own census, 25.6 s and 86,765 working samples of that
worker's 89,154, is what the remaining work inside that worker is ranked on:

| cluster | share | issue |
|---|---|---|
| x87 emulation | 29.8% | #162 |
| dispatch (`x86p_jit_engine_run` + the intercept) | 13.96% | #166 |
| flags and ALU helpers | 4.5% | — |
| SSE through a scalar C helper | not in the profile | #167 |

The SSE row is closed and the x87 row has been re-shaped rather than shrunk.
Both are described below, with the translated guest block itself now 28.30% of
that worker where it was 21.9% — the code the route is supposed to be running
has gone from a fifth of the worker to more than a quarter of it, because two
families of helper crossings were removed from around it.

Of that last row, the 0.91% that was `x86p_cond` is largely gone: x86port
`f94ad4a` derives a condition inline from the kind that wrote the flags, and
**96.2% of the conditions this route translates now take that path** (#168).
The remaining 3.8% are the Add, Inc, Dec and explicit-EFLAGS kinds, which the
census in the heartbeat counts separately so the next derivation can be ranked
rather than guessed.

Of the dispatch row, the cheapest fix is now **ruled out by measurement rather
than by argument**. x86port `4c1c5c8` counts, per block ENTRY, the times the
block entered was the one just left — exactly what lowering a self-exit as a
WebAssembly `loop` would remove. Over this route it is **23,248,130 of
454,767,532 entries, 5.1%**, so that change is worth about 0.7% of the worker
and is not the lever (#166). General chaining to a known successor is 67.2% of
exits and remains open; sizing it needs the successor actually taken, which is
not measured. At 13.96% this is now the largest cluster after x87.

**The SSE row is closed: the lowering is written, landed and in the product.**
The gate that had to be answered before writing anything passed first. A
temporary census in `x86p_wasm_simd_arithmetic` counted the guest's MXCSR per
operation rather than per `LDMXCSR`, and printed all sixteen buckets including
the empty ones. Over **317,883,827 SSE arithmetic operations** on this route the
control word is round-to-nearest with flush-to-zero and denormals-are-zero clear
on **100.00%** of them, which is the one mode WebAssembly's `f32x4` arithmetic
produces — the opposite of the answer the same question gave for x87 in #162,
where rounding control moved on 1.65% of operations and killed that plan. Four
opcodes account for every one of those operations, summing to the denominator
exactly: `MULPS` 37.91%, `ADDPS` 37.40%, `SHUFPS` 20.91%, `XORPS` 3.78%
(`ORPS` ran three times; nothing else ran at all). Each maps to one host
instruction, `SHUFPS` to `i8x16.shuffle` with the lane indices baked from its
decode-time immediate. `emit_wasm` now has the `v128` type and the `0xFD`
prefix, and the product reports `100 of 164 SIMD instruction(s) emitted as host
SIMD` with the remaining 64 naming the forms that still cross out of the module.
The scalar helper no longer appears anywhere in the guest worker's profile.
#167 holds the tables and the evidence.

x87 has come from 47% to 29.8% across seven landed x86port changes. Three of
them removed the *moving* of float values across the module boundary: the exact
ext80 widening (`70e6536`), the pop fusion (`30ad283`), the inline FLD m32/m64
widening (`0ddf304`) and now the inline FST m32/m64 narrowing (`cc924a1`). The
widening dropped `x86p_wasm_x87_load_bits` and `x86p_x87_reg_from_operand_bits`
from 5.35% of the guest worker to 2.52% together, with 3,161 of the 3,396 memory
x87 load sites (93.1%) taking the emitted form — the rest are FILD, a different
conversion. The narrowing is the mirror in placement but not in arithmetic,
because a store rounds: one shared acceptance rule
(`x87_ext80_narrow.h`) states exactly which ext80 values the ordinary
round-to-nearest-even path may narrow itself, and the C fast path and the
emitted WebAssembly are held to it by a differential test in a real engine.
Its two frames, `x86p_x87_operand_bytes_from_reg` at 4.28% and
`x86p_wasm_x87_store_at` at 3.60%, are **not in the profile at all** after it,
and the product reports **3,906 of 3,932 x87 store(s) narrowed in the block**
(99.3% of the sites this route translates).

What is left in the x87 row is the arithmetic itself, not the moving of values:
`x86p_x87_arith_raw` is 16.71% of the guest worker and the Bochs-derived
softfloat under it another 5.2%, which together are two thirds of the cluster.
That is the part #162 has not touched, and it is now the single largest frame
in the run.

No frame-rate gain is claimed for either change. The store build measured
13.042 ± 0.025 presents/s at host load average 35.67 against 12.707 ± 0.010 at
load average 5.0; the host moves this route by far more than either effect, so
the profile shares above are the evidence and presents/s is not.
Frames track that worker one for one — proved when the host took half of it
away mid-capture and block entries and presents/s both fell 47% in the same
windows — so the census is a roadmap and not just accounting. It is also not
enough on its own: zeroing every row above leaves the route short of playable.

**The retail route now reaches gameplay in a browser**, which it had never
done. Driven in Zen (Firefox 156) over Marionette with a real key press through
`WebDriver:PerformActions`, the packaged product boots from its saved
installation, renders the main menu, takes the selection and loads a level that
then renders continuously with its HUD -- 2,063 presents over 265 s, no abort.
What had ended that run with "native code called abort()" was x86port's room
check counting the wrong resource: a translation is filed in a BLOCK RECORD and
records are published through engine MODULES, compaction gathers up to
thirty-two records into one module, and `x86p_jit_storage_room()` compared the
MODULE count with the RECORD capacity. With 65,536 records the module count tops
out near 2,000, so the check answered "room" while every record was taken,
`evict_for_room()` evicted nothing, and the refusal that followed became
`kX86pRunOutOfCode` and an abort (issue #177). x86port `e2c4ca9` counts the
records, raising the count where a record is actually made live rather than
where a free slot is found; `tests/test_jit_storage_wasm.c` fills every record
against the shipping storage and reports `OutOfSlots` where the old comparison
reported `Room`. The heartbeat now shows that path working: evictions
attributed `252 the module slots, 133 the live-module ceiling`, where the record
limit had never asked before. **The frame rate on that route is still far short
of playable, but the largest single line in it has been cut.** The frame was
124.5 ms with 49.3 ms of it inside `SDL_WaitAndAcquireGPUSwapchainTexture`, on a
renderer recording 2.65 ms of host draw -- and the frame timing now counts the
acquisitions that returned in under a millisecond, which no browser turn fits
in, so a fixed per-frame cost can be told from a few stalls: **12 of 1,603
returned promptly**, so 99.3% of frames blocked. SDL's WebGPU backend allows two
frames in flight by default, and in a browser the report that a submitted frame
is done arrives about a frame after the work does, so at a depth of two it is
always still outstanding when the next frame starts. `kGpuFramesInFlight = 3`,
set where the swapchain is claimed, gives that report a frame of the guest's own
CPU work to arrive in. Measured on the same route: **122.9 ms a frame became
94.3 and 96.1 across two runs, the swapchain wait 52.1 ms became 36-40 ms, the
acquisitions that did not block went from 0.6% to 22%, and the run carried about
30% more frames.** A depth of five measured identically to three, so the depth
is no longer what bounds it; 78% of acquisitions still block for about 36 ms and
issue #178 records what was tested and retired on the way, including a
reordering of the SDL fork's wait loop that measured inside this route's own
spread and was not landed.

The frame rate is still short of playable. The route a player actually takes
used to be worse than the gameplay test, and **that is fixed**: the packaged product started from its saved
installation now boots through the legal screen, the six intro FMVs and the
main-menu load and renders the menu continuously. It had wedged instead, first
at the retail "Loading..." prompt and later one phase further on, with 99% of
every interval inside `KERNEL32!Sleep` (issue #158). The cause was this port's
scheduler, not the title: `scheduler_has_waiter()` counted any thread parked in
a condition wait as a thread the guest lock could be handed to, and the
hand-off promise in `threads_yield.cpp` then waits until somebody else has taken
a turn. XMen2.exe's gamepad-enumeration loop sleeps 83.3 ms an iteration
through `igPthreadThread::internalSleep`, and a thread sleeping out a deadline
cannot take a turn, so every quantum yield waited out that deadline and the
whole product advanced at the sleeper's 12 Hz. `src/native/threads_ready.cpp` now
owns the rule: a condition waiter is a candidate when a broadcast has reached
it or its deadline has passed, never merely because it is parked, and the
broadcast path issue #149 depends on is preserved by marking waiters ready when
they are signalled (`tests/test_threads_ready.cpp`, 15 checks). Measured on the
same Zen retail route: **0 presents in six minutes became 2,969 at a sustained
50 per 5 s, draws per 5 s went from about 40 to about 12,000, and the longest
lock hand-off fell from 398 ms to 2 ms.** Two instruments were needed to get
there and both stay: `KERNEL32!Sleep` was not counted anywhere, so the
heartbeat's wait line read "+0" through a stall that was almost entirely
Sleep -- it now lives in `kernel32_wait.cpp` with the other blocking waits and
feeds the same counters -- and a bounded census beside them names the guest
call sites that called it. The gameplay test route is unaffected by the fix
(it runs one guest thread, so it never parked) and still measures about 9.8
presents/s at 117 ms a frame, of which 22 ms is the swapchain wait. That is not the guest-memory
window: `tools/live_case.py cutscene-skip` boots the retail flow, loads a map
and runs a cutscene 11/11 on both the ordinary desktop binary and on
`build/native-window/x2native` built with `-DX2_GUEST_ARENA_WINDOW=1`.
`tools/web_console.py` is the instrument that made this measurable — it records
every console line over CDP, where WebLua's own buffer held 50 and none of them
the heartbeat. The heartbeat now also reports invalidation in both halves — the
calls x86port received, the guest bytes they named, the cached blocks they
actually dropped, and which of guest memory's three operations asked — so the
residual translation churn can be attributed rather than guessed at. The window
is committed in full before the first frame, so its regions in `guest_layout.h`
are sized to measured reach plus headroom (issue #159): 848 MB of guest window
and 0.96 GiB of wasm memory in all on `#test-play`, where it had been 2.5 GB and
2.53 GiB, and `guest_layout_report` prints each region's reach at shutdown.
An invalid-ZIP run also emitted Emscripten's main-thread blocking warning, so
a clean browser console remains unproven.
The title CMake path compiles and links its native owners for Emscripten 4.0.16.
`tools/build_web.py` consumes the shared `web-port` dependency prefix and stages
an explicit asset-only release under `build/release/web`.
Two mechanisms recorded here have since been root-caused and fixed: the
wait-bound stall that spent 178-361 ms per `WaitForSingleObject`/`SuspendThread`
was the guest-lock hand-off starving woken waiters under Emscripten (issue
#149, fixed in `src/native/threads_yield.cpp`), and the args-run plateau at the
retail intro was the web entry point's `argc == 2` route test dropping the
gameplay-test request (issue #151, fixed in `src/web/web_request.cpp`). A
packaged browser run of either route now advances scenes/draws/presents
monotonically with no abort. **The black canvas is fixed (issue #152, closed
2026-09-19): the browser renders the game.** Its cause was in the pinned SDL
fork's WebGPU backend, not in this port. WebGPU makes a strip topology's index
format a property of the pipeline and validates it against the bound index
buffer on every indexed draw; the backend created every pipeline with
`IndexFormat::Undefined`, so the game's first indexed triangle strip failed
validation and **invalidated the entire command buffer**, discarding every
other draw in that frame. That is the exact shape of every reading in #152:
draws submitted, `refused 0`, real GPU time spent, nothing on screen. A strip
pipeline is now created once per index size and the draw picks the matching
variant (`SomeoneIsWorking/SDL` `78419c3f0`, pinned through `shared/web-port`
`faee8c5`). Measured on the Dead Zone route in the browser at that pin, with
`present_luma=50`:

```
before: composed mean 0.0  max 0   nonblack 0.0%  | scene mean 0.1  max 191 nonblack 0.1%
after:  composed mean 33.4 max 255 nonblack 80.2% | scene mean 33.4 max 255 nonblack 80.2%
```

with zero uncaptured WebGPU errors in a five-minute run, and `composed ==
scene` as it always was natively. Interactive visible play is now limited by
frame rate (about 14 presents/s on that run), not by the picture.

What made the defect findable was access, not a new instrument: the port now
takes `--env NAME=VALUE`, routing a diagnostic override through the same
configuration owner and whitelist as the environment, so the browser -- which
has no environment -- can arm one. `X2_FRAME_DUMP=busy:100` then answered on
the first dumped frame. An unknown or malformed name is refused, because a
diagnostic that quietly fails to arm looks exactly like one that found nothing.

Two earlier hypotheses were refuted on the way, and the checks that refuted
them stay in the battery: **every renderer self-test now passes identically on
both hosts, `gpu selftests: 15 of 15 passed, 0 skipped, 0 failed`.** Getting
the first such reading required two changes. The battery returned at its first failure, so the browser's
`gpu multistage selftest: FAILED` hid the four checks below it -- including the
two draw-path checks #152 was built to ask -- and their silence read as a pass;
it now runs every check and ends with that denominator. With them running, the
browser answered the open question: `gpu lit/mvp draw selftest: PASSED`, which
**refutes** #152's `VertexState` uniform-buffer-packing hypothesis. The one
real browser-only defect the battery could see was the mip control sample, and
its cause was in the pinned SDL fork: `WEBGPU_CreateSampler` read a sampler's
`max_lod == 0` as "no clamp" and substituted 32.0, so every sampler this port
created with mipmapping off sampled the whole chain. The Vulkan and D3D12
backends pass `max_lod` straight through; only this one reinterpreted it.
Fixed in `SomeoneIsWorking/SDL` `bc00fae6a`, pinned through `shared/web-port`
`7b66fea`.

That fix did not move the black canvas on its own, and the check that followed
it removed the renderer from suspicion entirely. Every pixel check the battery
had drove `gpu_offscreen_begin`, into a texture it made itself, so none of them
touched the scene texture the game's own probe reads. `gpu_frame_draw_selftest`
drives `gpu_frame_begin`/clear/draw/`gpu_frame_end` the way the engine does and
reads that texture; it discriminates (suppress the draw and the centre comes
back the clear colour) and it passes on both hosts. Finding out that it needs a
window was worth keeping: **headless `gpu_frame_begin` draws straight into the
headless target and never touches the scene texture**, so a headless run is a
structurally different frame path from the shipping one. With the renderer
cleared, the draw dump above named the real cause.

- **W1, runtime execution: shared boundary verified, title integration partial.**
  Pinned x86port `40c667a83d8b0033690420ad960cc6b1168823c6` and jit-common
  `76c3285440428a58676cf9f8e0b5efec751ce214` instantiate emitted modules, publish
  indirect-table entries, dispatch guest blocks and reclaim cache entries.
  The pinned suite passed 43 native tests (including the lowering oracle, 1097
  checks with 38 of 38 lowered blocks executed in a real WebAssembly engine and
  matching the interpreter field for field) and 44 Emscripten/Node tests with
  `test_jit_wasm` reported skipped for want of an oracle in those trees. Its
  WASM module owner now reclaims one selected cached translation instead of
  flushing every 1,024 modules; a two-worker test verifies worker-local JIT
  instances. The WebAssembly host now binds its 45 imports once per worker.

  Translation on the wasm host has a per-block floor, measured at ~26 us per
  block against ~2.2 us per instruction, so real code at ~5 instructions per
  block spent about 70% of every translation on the floor (native has none:
  1.8 us per instruction at both 4 and 64). Pinned x86port `75b2cec` makes a
  block continue past a conditional -- the taken path already carries its own
  exit, so the fall-through proceeds in the same body -- which raised the real
  title from 5.4 to 9.7 instructions per translated block. On the identical
  300 s driven browser route at equal wall duration, frames presented went
  245 to 405 and 402 (two runs of the new engine against one of the old),
  average frame wall 1063.1 to 666.6 and 671.5 ms -- within 1% of each other,
  so about -37% -- and executed guest instructions 11.87M to 20.97M. No
  refusals and no aborts on any arm. The
  real title has executed tens of millions of guest instructions with zero
  refusals or fallback, but no interactive gameplay is established and
  667 ms/frame is not playable.

  That 667 ms/frame has since come down by roughly an order of magnitude on the
  same driven browser route. Measured as medians over about fifty steady
  five-second windows -- not means over the last N windows, which span different
  parts of a route that is not uniform -- the route now presents **14.40
  frames/s (72 per five seconds, IQR 71-73), about 69 ms/frame**. The ladder is
  recorded in the issues rather than repeated here: guest memory operands got a
  flat window and a page table (#158), the frustum cull and the SSE, condition
  and x87 paths stopped crossing the import boundary per operation (#165, #167,
  #168, #162), the most-crossed import was ranked by time rather than call count
  (#169), and x87 arithmetic was answered by encoding-level rules proven against
  hardware, then fused into the register file, for +2.9% and +4.3% against the
  same baseline (#162, x86port `c38c5ad`). A multiply-only control build
  reproduced the baseline exactly, so those two gains belong to the change and
  not to the machine. **This is measured frame progress on a driven route, not
  qualified interactive gameplay**, and 69 ms/frame is still not playable; the
  next measured lever is block chaining, whose ceiling #166 puts at about 9%
  with 65.4% of dispatches going somewhere the block already knows.
- **W2, rendering: verified in the browser; the picture is correct and the
  frame rate is not (issue #152 closed 2026-09-19).** The defect below was an
  indexed-strip pipeline validation failure in the SDL fork's WebGPU backend
  that invalidated whole command buffers; the paragraph above records the fix
  and its measurement. The investigation it describes is kept because its
  refutations remain true. The maintained SDL WebGPU fork
  creates a device on a worker, renders, reads pixels back and presents a blue
  SDL canvas in an isolated browser; `--vk-selftest` genuinely PASSES in-browser
  (its apparent hang was a console-log-batching artifact, fixed in
  `src/web/browser_log.cpp`). The composite/capture/blit MECHANISM is now proven
  correct three independent ways: the passing offscreen selftest, a new sustained
  per-frame real-swapchain-composite probe (`testgpu_webgpu_sustained.c`, 100%
  nonblack), and a new cached-retained-texture-reuse probe across 40 cycles
  (`testgpu_webgpu_retained_reuse.c`, 100% nonblack every cycle) -- both new,
  diagnostic-only, in the scratch fork, not upstreamed. Boot presentation
  blackout was checked and ruled out (never arms for `--test-deadzone`/
  `X2_BOOT_MAP`). A real-title composite call was traced live (temporary
  instrumentation, reverted): clean parameters, valid textures, no SDL or WebGPU
  error. **The defect is therefore upstream of compositing, in the actual
  fixed-function draw path that fills `g_scene`.** A same-route native
  comparison (`scratch/web/native-window-luma2.log`, confirmed same
  `X2_BOOT_MAP=act1/deadzone/deadzone1` boot) refutes the earlier "still
  loading" theory: native reaches real, stable visible content (`scene mean
  38.3, nonblack 54.9%`) after only 2 draws, while the browser's own `scene`
  readback stays flat (`mean 0.1, nonblack 0.1%`, one stray bright pixel) across
  3212 real draws over 295 wall-seconds (`refused 0`) on the identical route --
  a >1500x gap no loading-speed explanation covers. **Confirmed distinct from
  the framerate problem, not subsumed by it (2026-09-18):** the same
  long-running session, checked again after 1262s / 130,178 real draws / 1601
  presents, shows draws-per-scene climb from 2-9 to 278, texture stage 1 go
  from unused to 1050 draws, combiner args go from 100% default to 2430
  non-default, and 4800 real `SetVertexShaderConstant` calls -- every marker of
  real, varied, loaded gameplay geometry -- while `scene read mean 0.1 max 191
  nonblack 0.1%` stayed byte-identical to the very first sample. Slow-but-
  correct drawing would show the reading changing as more loads; it has not
  moved once across two orders of magnitude of draw-count growth. Leading
  candidate: the fixed-function vertex shader's `VertexState` uniform block
  (`src/gpu/shaders/d3d8_fixed.vert`) hand-pads many bare `uint` scalars between
  `mat4`/`vec4` members for Vulkan/GLSL std140 layout; if the fork's WGSL
  cross-compilation does not reproduce that exact packing, the `mvp` matrix (and
  every field after the first mismatch) reads garbage, degenerating ordinary
  scene geometry off-screen. Existing self-tests only ever exercised
  D3DFVF_XYZRHW (the pretransformed branch, `vs.pretransformed`), never
  D3DFVF_XYZ + lighting (`vs.mvp`, `vs.world`, the material/light fields) --
  a real, narrower coverage gap. A new `gpu_lit_mvp_selftest()`
  (`src/gpu/gpu_selftest.cpp`, wired into the `--vk-selftest` battery) draws
  through exactly that branch with an identity MVP/world and a known material
  emissive colour: it PASSES natively, confirming it is a valid discriminator,
  but its in-browser result is not yet obtained -- the WebLua diagnostic route
  needs a primed install profile and an explicit `#play` click before
  `?arg=--vk-selftest` reaches the module (`web/app.mjs` only starts the
  runtime from a button handler, never from the URL alone), which the
  gameplay-observation instance above did not have configured. The game-to-GPU
  draw path, the wait convoy (#149) and arg routing (#151) remain excluded as
  unrelated.
- **W3, threading and memory: partial.** The product proxies its entry point to
  an Emscripten pthread and transfers its canvas to that worker. Guest sparse
  mappings preserve the 32-bit guest address space without a contiguous 4 GiB
  heap reservation. The current main-thread isolation service worker was observed
  working on a local host without isolation headers, including a reload after the
  HTTP server was stopped. The browser package links and stages an asset-free
  release; its malformed ZIP path reaches the native bounded reader and refuses
  the input. Title guest threads now use worker-local JIT instances and apply
  foreign-worker mapping invalidations before resuming translation. The live
  browser run reached three created guest threads without repeating the former
  worker-local module-map exception. SDK shutdown still joins the OPFS backend worker on the browser
  main thread; unmount removes the file-handle teardown but not that backend
  lifecycle gap. A clean 150 s run of this build on a real 2.37 GiB install
  boots the retail Dead Zone boot hook, loads the world and presents 59 frames
  without aborting: 113.3M guest blocks entered (1,144,722 translated, 0
  refusals, 0 cache flushes), 516 draws in 56 scenes, `frame wall avg 2125.7 ms
  min 237.5` of 55 intervals, `host draw 0.39 ms/frame`. The wait convoy that
  run's hot-entry-point probe exposed -- `WaitForSingleObject` 178 ms/call and
  `SuspendThread` 361 ms/call while guest bodies cost 4.8 ms -- was the
  guest-lock hand-off re-winning its own `sched_yield()` on an Emscripten
  worker (issue #149); with the `threads_yield.cpp` promise in the packaged
  build the same route fires winmm at 60/s, reports `worst oversleep 118 ms`
  and hand-offs waiting at most 15 ms, and advances to 396 scenes / 395
  presents with no abort. The heartbeat now prints how each park ended
  (`parks N signalled, M timed out`) so a future overage cannot be
  misattributed. Earlier browser runs that ended by themselves with
  `Aborted(native code called abort())` after 75 s, having entered 37.4M blocks
  and presented a single frame, were a DOM callback dispatched to a thread whose
  mailbox has closed (issue #148). A stop now reports why: the port installs
  x86port's diagnostic sink, whose default writes to a worker's standard error
  that never reaches the page, and the page's console is written in blocks
  rather than one proxied round trip per line. Interactive gameplay remains
  unqualified.
- **W4, local install and persistence: partial.** The shared web-port worker OPFS mount and
  bounded streaming staging passed actual browser read/write, duplicate-input,
  concurrent-import and failure-cleanup checks. The page requests persistent
  storage and reports when the browser refuses it. The title entry delegates ZIP
  parsing and complete-install validation to the same native owners as desktop/Android;
  the browser writes an OPFS ready marker because directory rename is unsupported.
  A full real-game import, validation, ready marker, and reload without
  reimporting were observed. Save persistence and offline gameplay remain open.
- **W5, floating point: shared software boundary verified.** The pinned runtime
  uses software x87 on WASM instead of unsupported host rounding controls; its
  software suite passed 3,140 checks, while the x87 lowering suite adds 4,518
  translated checks. SIMD, integer-tail and sparse suites are likewise shared
  runtime evidence rather than title gameplay evidence.

**The retail boot's wedge is the title refusing, not the port hanging.** The
`#play` route -- the one a player takes -- reaches "Loading..." and stops, with
one guest block, a two-byte `JMP $` at `0x00403210`, taking 83.6% of every
block entered. That block is the tail of the title's own fatal handler, which
prints "Allocation failure: Reason = ..." through
`libIGCore.dll!igOutput::toStandardOut` and then hangs on purpose; it is called
from `libIGCore.dll!igMemoryPool::allocationFailure` (issue #158). So the
browser's guest allocator runs out and the game stops itself. The reason code
and the failed size are still unknown, because this port never prints the
title's own standard output -- a diagnostic gap of its own. This supersedes the
earlier localizations of that wedge to thread suspension and to the guest
memory window, both of which were wrong.

**Firefox-family gameplay now renders, and three separate defects had to go
first.** On Zen 1.22.2b (Firefox 156) the run aborted about four seconds in
(issue #176). (1) The runtime published one WebAssembly module per translated
block, and Firefox refuses new modules long before the arena's 65,536 slots are
used; blocks are now re-lowered 32 at a time into one shared module, with each
block's indirect-table entry ADOPTED so its address never changes and the
singles released. (2) Emscripten's Dawn binding handed the whole wasm heap to
`setBindGroup`, which Firefox rejects once that heap passes its 2 GB
ArrayBufferView limit, killing the render thread; fixed in the maintained fork
`SomeoneIsWorking/emdawnwebgpu` (`500f12c`, a bounded `HEAPU32.subarray` at
three call sites) and wired through SDL and `shared/web-port` rather than
carried as a patch. (3) Eviction dropped ONE block, which frees nothing when 32
share a module, so the engine flushed the whole cache instead -- 94 flushes, a
14.4 MB working set down to 50 KB; x86port now evicts a module at a time.
With those three the game renders and presents. A fourth then bounded the frame
rate: a refusal taught a permanent live-module ceiling, and the refusal Firefox
actually gives is memory pressure, not a count -- measured, it refused a
121,950-byte module with **863** modules live, and a page that releases is
accepted again at once. x86port `9201965` retires a ceiling once the arena has
backed off below it, so the engine gets to answer again. Re-measured on the same
route: **evictions fell from 1,641 to 135 and dropped blocks from 51,664 to
3,335**, with the run reporting `2 ceiling(s) in force, 2 of which did not
survive the back-off`. Frame rate is unchanged by it at about 8.4 presents/s
(frame wall avg 119.6 ms, host draw 5.39 ms, host upload 1.30 ms, swapchain
wait 25.10 ms), so what bounds Firefox gameplay now is guest execution and the
submit, not the module arena.

**Zen frame-time baseline (2026-09-29).** `tools/zen_play.py` owns the Zen
measurement end to end: it serves `build/release/web` without isolation
headers, launches a throwaway headless Zen profile under `scratch/zen/` over
Marionette, installs the game ZIP once, clicks `#test-play`, and reads the
heartbeat from the browser's stdout. The heartbeat now carries the frame-time
p50/p95/p99 over only the intervals since the previous beat
(`gpu_frame_timing_window_percentiles`). On Zen 1.22.3b, 1280x720, Dead Zone's
opening conversation, after a 60 s warm-up: **median p50 49.7 ms, median p95
75.9 ms, steady 19.6 presents/s** (28 windows, 2,479 frames); swapchain wait
4.9 ms/frame, 61,153 blocks translated into 1,908 modules, 105 evictions all
asked for by the live-module ceiling. Later runs on the same build read 12-16
presents/s while other sessions loaded the machine, so compare builds only on
a quiet host.

Next step: attribute the Zen worker's time. Firefox's startup profiler
(`MOZ_PROFILER_STARTUP*` through `flatpak run --env`, written by
`MOZ_PROFILER_SHUTDOWN` inside the profile directory, the only path the
sandbox may write) produced a profile of the PARENT process's workers only;
the game's pthread workers live in the content process and were not in it.
Capture the content process (for example `MOZ_PROFILER_STARTUP_FILTERS=*` or
starting the profiler from Marionette's chrome context and saving with
`Services.profiler.dumpProfileToFileAsync`), resolve `x2native.wasm` frames
with `build/web/x2native.js.symbols` as `tools/web_profile.py` does, and fix
the heavy operations it names.

Gap: build/link progress and shared synthetic tests are not browser gameplay or
performance evidence. The acceptance contracts and current build entry point are
in [web-release.md](web-release.md). A deployed artifact, explicit fallback denominators, representative interaction,
and offline save/relaunch evidence remain required before this capability is
verified.

### S023 — seamless LAN multiplayer without GameSpy's servers: partial

Target capability: a normally started game hosts a LAN session, and the main
menu finds other hosts on the network and joins one, with players dropping in
and out freely and no GameSpy account or server. The retail PC release's only
multiplayer route was *Play Online*, which logs in to GameSpy's Peer chat
service before offering a lobby; those servers are gone, so the baseline has no
working multiplayer at all.

Observed subset: the retail lobby works on the LAN. Two isolated instances on one
machine: one hosts through Play Online → Host, the other's Server Browser lists
it by the game's own broadcast query, joins, and both control their own heroes
in the same level. A client quitting is shown on the host as the game's
"Player(s) have been dropped from the game", and the host continues. The Peer
login is answered locally (`lan_login.cpp`), `gethostbyname` answers as Windows
does (`winsock_resolve`, `test_winsock_host`), adapter-bound datagram sockets
receive broadcasts, and the co-op participation policy maps seats to game
players so it leaves network players alone (`test_player_participation_policy`).

Joining a game in progress works as a re-formed session: the host captures the
running campaign, hosts it as a saved campaign through the retail lobby, and
the joiner joins and readies through the same menus; everyone reloads at that
state (`x2::lan::SessionDirector`).

Seamless entry is built on the port's own presence service (UDP 5166,
`src/net/`, `x2::lan::Coordinator`): a game being played announces itself, the
main menu's first row becomes "Join <host>", choosing it asks that host to
re-form, and the joiner walks into the lobby once it opens. A client whose host
re-forms leaves through the game's own lost-connection dialog and follows the
host back. GameSpy's NAT negotiation, which links every pair of clients once a
session has three players, is answered on the LAN (`x2::lan::NatNegotiation`,
`test_lan_rendezvous`). Observed on one machine with three isolated instances:
A playing alone, B joins from its menu row, then C drops in; A re-forms for
three, B rejoins, B and C pair, and all three load the same scene
(`test_lan_presence_protocol`, `test_lan_presence_policy`).

A client choosing Quit Game with three players leaves the other two playing
and stays at its main menu with the Join row offered; the host's network pause
resumes once every player readies with the in-game Back key (keypad 6 on the
keyboard by default).

The route also works across two network stacks. On 2026-09-25, A ran in an
unprivileged network namespace at 10.77.0.1 and B in a child namespace at
10.77.0.2, joined only by a veth pair, each with a default route over it. B's
main menu offered "Join fedora" from A's broadcast. B joined, and both reached
the tutorial scene: the session had two players, with B as client 1.

A virtual network beside the default route also works. On 2026-11-11, each
namespace's default route was a dummy `eth0` on its own subnet, and the only
shared link was a veth `zt0` with no route over it, as a ZeroTier interface
has. Broadcasts go to every interface's directed broadcast
(`x2::net::lan_broadcast_destinations` on `lucent::net::lan_broadcasts`). B
heard A, A re-formed for two and started, and both loaded the tutorial scene.

Friends added by code reach each other with no shared broadcast domain
(plan [204](plans/0204-lan-play-with-friends-by-code.md)). On 2026-11-11, A at
10.77.0.1/24 and B at 10.88.0.2/24 were joined only by routed unicast. A asked
for an invite (`/lan?invite=1`) from the tutorial and B pasted its code
(`/lan?code=`). The meeting connected over direct UDP, and each side saw the
other as 10.254.0.2 (`lucent::p2p::VirtualLan`). B's menu offered "Join fedora",
A re-formed for two, and both loaded the tutorial scene.

When direct UDP fails, a friend comes through the game's embedded ZeroTier
node (`lucent::zerotier`), which starts when the online lobby's friend rows are
first shown and keeps its identity under the save root (`zerotier/`). On
2026-11-12, with A and B as above, a lab root in A at 10.77.0.1:9993
(`lan.zerotier_roots`), and every UDP datagram between A and B other than root
traffic dropped in B, A tapped Your code and B tapped Join by code. Both logged
`connected over ZeroTier`, B joined from its main menu's row, and both loaded
the tutorial scene in one session of two.

The public roots work the same way. On 2026-11-12, A and B each ran in their
own rootless pasta namespace, NAT'd to the internet through the host, with
every UDP datagram to the host's LAN, ULA and public addresses dropped in both
and `lan.zerotier_roots` empty. A tapped Your code, and B tapped Join by code.
B's node was on its network 14 s after it started, the meeting connected over
ZeroTier at most 12 s after B's tap, and both loaded the tutorial scene in one
session of two. The release AppImage, built in its Ubuntu 22.04 container,
links the same node.

- no: the Windows build run under Wine with a friend over ZeroTier (it
  cross-builds with libzt).
- no: an Android APK with libzt installed and run (`libmain.so` builds).

Input lag and correction (2026-11-12, `scratch/lan-pub/measure.py`): after
the tutorial map loaded, B pushed its touch stick at a wall time both players
share and each sampled `/party` every 3 to 25 ms. Cyclops took the same path on
both screens, and no sample on either stepped back along the run, so a remote
hero is not corrected. B's hero moved 72 ms after the push over the lab relay
and 170 ms through the public roots; A showed each position a median 3 ms
(max 15) later over the lab relay and 57 ms (p90 62, max 79) through the public
roots. From B's tap on `Join fedora` to its seat in A's room took 12 s on
the lab, 16 to 17 s through the public roots.

Two players keep the session through the tutorial's opening cutscene: while a
session lists more than one player the cutscene skip is not offered, since a
skip taken on one machine alone desyncs the game's checksum
([#209](issues/0209-a-skipped-opening-cutscene-drops-the-network-session.md)).
After the opening, the client moves its own hero by touch and by pad, and both
screens agree to within a frame. A late frame keeps a held stick held
([#210](issues/0210-a-late-frame-lets-go-of-the-held-touch-stick.md)). When
the other player leaves, the touch overlay goes with the retail HUD rather than
leaving empty rings
([#211](issues/0211-the-touch-rings-outlive-the-retail-hud-when-the-other-player-leaves.md)).

Gaps: drop-out re-forms nobody (the others continue in the same session, which
is the retail "dropped" path); and no run has had an Android device in it. Two
physical machines over Wi-Fi loaded the host's running campaign together on
2026-12-25. Issue [#188](issues/0188-lan-multiplayer-has-no-route-without-gamespy.md)
holds the recovered flow.

Options > Gameplay > LAN Games says anyone on the same network can join, and
Off leaves only friends added by code (`src/net/lan_access.hpp`, issue
[#230](issues/0230-online-play-could-reach-the-players-machine.md)).

### S026 — friends added by code from the game's own online menu: verified

The online lobby (`campaign_lobby`) has two rows under Host Game and Join
Game. Your code copies this machine's code to the clipboard, making one
first when there is none. Join by code takes the code on the clipboard. Each
row shows its step: Make one, Making a code..., Copy, Copied, Friend
coming..., Paste, Joining..., or why the last press did nothing. Once they are
connected the host's row says "N joined / Host now" and the friend's "Joined /
Wait for host"; the friend goes into the host's lobby by itself when it opens
(`live_case.py friend-by-code`, issue
[0269](issues/0269-connected-friends-do-not-find-each-others-game.md)). The rows work by pad, keys, mouse and touch. The lobby menu is
derived from the install (`src/native/friend_code_rows.cpp`); the cards are
drawn under Join Game (`src/native/lobby_friend_cards.cpp`). Plan
[204](plans/0204-lan-play-with-friends-by-code.md), stage 2.

Evidence (2026-11-11, `scratch/lobby/two.py`): A at 10.77.0.1/24 and B at
10.88.0.2/24, in rootless namespaces with no shared broadcast, each a hidden
window on one X11 desktop. A drove the menus by pad: Play Online, Ready, then
Your code, which showed Copied with the code on the clipboard. B drove them by
touch: a tap on Join by code read that clipboard, and both machines logged
`a friend joined over direct as 10.254.0.2`. Both lobbies then showed
`1 friend joined` on both rows. After A re-formed as a LAN lobby, B's main
menu listed `Join fedora`. A tool proves the copy and paste only under X11:
Wayland offers the selection to the focused window alone, and a hidden
window is never focused.

On 2026-11-12 both players went the whole way by touch on fresh profiles: A
hosted through Host Game and Post Game, B tapped `Join fedora` after its trip
to the online lobby, A tapped Start Game, and both loaded
`act0/tutorial/tutorial1` in one network game (issues
[0205](issues/0205-the-main-menu-join-row-does-nothing-after-play-online.md),
[0206](issues/0206-a-host-with-no-campaign-running-cannot-start-a-lan-game.md)).

### S022 — native Windows host package and CI release: verified

Evidence: `tools/windows_deps.py` provisions a checksummed llvm-mingw
toolchain and static SDL3, SDL3_image, FreeType, zlib and FFmpeg.
`tools/build_windows.py` then cross-builds `x2native.exe` (PE32+ x86-64) and
every test with no warnings. Under Wine 11:
- `--fault-selftest` reports all five fault kinds.
- `--selftest` against the retail install fails 0 of 92 checks.
- A headless boot presents 17 frames by 5 s and 2027 by 60 s. jit-common's
  Windows code regions are a dual-mapped section, so publishing never calls
  `VirtualProtect`.
- An `abort()` writes the crash record.
- The `windows-x86_64` CI job builds and passes every host-boundary test
  natively on the runner (run `37489972297`).
- CTest through `wine` passes every host-boundary test.

- `tools/package_windows.py` zips the Release `x2native.exe` as
  `X-Men Legends II.exe` with `ui/` and the `xmen2-package.txt` marker into
  `X-Men-Legends-II-windows-x86_64.zip` (5.9 MB). The executable's imports are
  27 Windows system libraries (KERNEL32, USER32, GDI32, WS2_32, the Universal
  CRT `api-ms-win-crt-*` set and the like); the packager refuses any other.
- Unzipped into a fresh folder and run under Wine 11 from it alone:
  `--fault-selftest` reports all five fault kinds, `--selftest` against the
  retail install fails 0 of 92 checks, and a headless `--d3d8` boot presents
  1443 frames by 47 s. With the build tree's `ui` folder moved away, a windowed
  run still initializes the Port Settings overlay, so the resources load from
  the package. With no install configured, the first-run picker appears
  ("Choose XMen2.exe, or a ZIP containing exactly one XMen2.exe ...", Quit and
  Browse).
- `x2native.exe` is a GUI-subsystem program (PE `Subsystem 2`, CMake
  `WIN32_EXECUTABLE`) in every Windows build, so a double-click opens no console.
  Redirected stdout and stderr still reach pipes and files, and the run log
  is written as before; a bare terminal shows nothing, so redirect or read the log.
- The `build-windows` job in `release.yml` builds the ZIP on `windows-2025`,
  unzips it and runs `--fault-selftest` from the folder, then publishes it.
  It passed in release run `37798996880`, and the ZIP ships in v0.3.0.

- The v0.5.3 ZIP under Wine 11, started with the install folder as its argument as RecompLauncher
  starts it, continued a save into `act1/insect/insect2` and drew the level (2026-12-22, issue
  [#146](issues/0146-native-windows-host-boundary.md)).

The project owner accepts the Wine runs as qualification (2026-10-08); no run
on Windows hardware has been made. Issue
[#146](issues/0146-native-windows-host-boundary.md) has the evidence.

### S024 — optional extraction-point revive: partial

Setting `gameplay.extraction_revive` (Settings, General, Gameplay): `off` keeps retail (a fallen
hero stays down), `free` (the default) restores the party and revives every other fallen character once when any
hero touches an extraction pad's 240x240x72 trigger box (again only after every hero has left), `paid` offers to
revive the fallen party on a pad for the retail cost. Grounding and addresses are in
[`RE/extraction.md`](../external/xmen2-decomp/docs/notes/extraction.md).

Observed on genosha1 with the real binary (`tools/live_case.py extraction-off`, `extraction-free`,
`extraction-paid`, judged from `GET /party`): with `off` a fallen hero stays down and nothing is
offered; with `free` heroes 250 beside the pad restore nothing, a party teleported onto the pad with a hero fallen is restored once with
no command, nothing happens while it stays or after it leaves, and it is restored again on
re-entry, and a fallen hero benched by a choose-team load stands on the bench after the pad; with `paid` the prompt shows the summed cost, a request with no money refuses visibly
and takes nothing, and F3, the controller's LB and a touch tap each deduct exactly the offered
total (200 per level-1 hero) and revive. Unit tests: `test_settings` (round trip, unknown value
refused), `test_extraction_revive` (cost floor and summation, refusal on short money, prompt
requests from key, pad and finger, entity table).

Gap: the energy refill from below maximum was not observed (health was); the shown cost was not
compared with a guest call of `0x004b8830`; what the get-up timer's `0x005252e0` `+0x1c8` check
asks (it decides whether a revive keeps its fraction) is not decoded.

### S025 — touch menus in the game's own art: verified

Touch menus drawn with the game's own panels, fonts, colours and focus art from the install,
laid out for fingers (G008). The menus `tools/scan.py` opens are native on touch, the online
lobby's included: the game draws them, nothing covers them, their rows
and footers are finger targets and a tap is their own pointer. The RmlUi touch menu and the menu pad
are deleted ([#199](issues/0199-native-touch-menus.md)). `tools/scan.py` reports no gap. The join room, which closes without a session,
was tapped in a two-game session on 2026-11-12 (two network namespaces joined
by friend code): Leave Room returned the joiner to the join options and the
host's room to one player; after rejoining, Ready turned the joiner's row
READY in both rooms and the host's Start Game began the game.

### S027 — in-game bug report: partial

F8, or `GET /bugreport?open=1`, asks for a report
(`src/diagnostics/bug_report_session.cpp`). The next presented frame is
captured as shown. At the following message pump the main thread holds:
guest time stands still (`guest_clock_freeze`), and idle frames redraw the
overlay with `shared/bug-report`'s form until the player saves or cancels.
The report is a `bug-report/1` folder (Lucent `lucent/bug_report.h`) under
`<user data>/bug-reports/`, for example `~/.config/xmen2/bug-reports/`.

A report carries:

- the screenshot;
- on a computer, the last 15 seconds as `recording.avi`, unless left out in the form (plan 0282);
- this run's log, without the user's name and home folder;
- the newest save and `x2native.conf`;
- the facts: the last map scene the game opened, the `/party` JSON, frames
  presented and guest seconds;
- a reproduction command that continues from that save with those settings.

`/bugreport` reports the state, and `summary=`/`description=`, `save=1`,
`cancel=1` and `close=1` (the page after a save) drive the form without a keyboard.

Evidence: `tools/live_case.py bug-report`, 11/11 on 2026-12-15, in a level
from the user's autosave:

- F8 opened the form.
- It stayed open 35 s; no wait watchdog fired, and the case does not
  establish that one would have fired without the freeze.
- It saved with the summary and the six files above, and the map fact was
  `maps/act1/insect/insect2.igb`.
- The guest answered `/party` again afterwards, and a cancelled report left
  no folder.

Gaps:

- The key is F8, not the shared ports' B: retail binds B to BindPower and
  binds no F8 (bl2 uses F8 for the same reason). A player who binds F8 in
  Key Bindings gets both.
- The form takes keyboard and mouse only: no gamepad, and touch and Android's
  soft keyboard are not tried.
- A replay from a report's reproduction command has not been run.

### S028 — the desktop packages update themselves: partial

Plan [#246](plans/0246-the-port-updates-itself.md). Options' Updates page and the main menu's line read the shared
`self-update` module; a new version is installed from the main menu only. Shown by
`tools/update_check.py linux|windows`; v0.5.12 replaced itself with v0.5.13 from the public page on Linux and,
under Wine, on Windows. Gap: the macOS package's update is not shown.

### S029 — anti-aliasing: verified

Plan [#253](plans/0253-anti-aliasing.md). Options > Video offers what the graphics card has of 2x, 4x and 8x, off by
default; the retail FSAA choice is not offered. Smooth Textures (plan
[#260](plans/0260-smoother-edges-than-8x-anti-aliasing.md)) extends it to what is painted in textures. Shown by `--vk-selftest` and on the Options page on
Linux.

### S030 — brightness: verified

Plan [#254](plans/0254-brightness.md). Options > Video > Brightness makes the picture darker or lighter; the middle is the
game's own. Shown by `--vk-selftest` and on the Options page on Linux.

### S031 — conversation skip: verified

Plan [#255](plans/0255-skip-conversations.md). Shown by `tools/live_case.py conversation-skip` on Linux.

### S032 — loading bar: verified

Plan [#256](plans/0256-loading-bar.md). Shown by `tools/live_case.py loading-bar` on Linux with files opened as slowly as a
phone's storage opens them.
