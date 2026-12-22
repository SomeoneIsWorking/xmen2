# Developing X-Men Legends II

How the port is built, run from source and put together. The page for players is the
[README](../README.md).

Hand-written native subsystems and overrides cooperate with `shared/x86port`'s runtime x86-32
JIT. The host maps the player's own PC PE images, translates every non-native guest path on
demand, and hands selected title and engine functions to native overrides. The direction is one
product built that way: [strategy](strategy.md). An explicit interpreter exists only in a separate
test target; the product enters a bounded, counted interpreter fallback only when JIT compilation
fails or is unsupported, or when executing emitted code would be unsafe, and those intervals
support no gameplay or performance claim.

No game content is in this repository: only the port's source and encoding-free analysis
metadata. Tools read the required files from a copy you own, located through a gitignored `.env`
(see `.env.example`). Without it they refuse: `--selftest` exits 77 (SKIP) and says nothing was
checked.

## Setup and run from a fresh clone

The host and packaging layers exist for Linux x86-64, Windows x86-64, Apple
Silicon macOS, and Android ARM64. The x86port ARM64 JIT backend serves both
Apple Silicon and Android. The arm64
Mach-O keeps the normal 4 GB `__PAGEZERO`; guest addresses are translated into
a separate reserved 4 GB arena instead of weakening the executable's page-zero
guard. Neither the test interpreter nor bounded per-block fallback can
substitute for a missing product backend.

Install `uv`, a C/C++ compiler (GCC or Clang), and the native development
packages. On Fedora/RHEL-family systems:

```sh
sudo dnf install SDL3-devel SDL3_image-devel ffmpeg-free-devel freetype-devel \
  glslc pkgconf-pkg-config vulkan-loader mesa-vulkan-drivers
```

On Debian 13 or Ubuntu 26.04 and newer:

```sh
sudo apt install libsdl3-dev libsdl3-image-dev libavformat-dev libavcodec-dev \
  libavutil-dev libswscale-dev libswresample-dev libfreetype-dev glslc \
  pkg-config libvulkan1 mesa-vulkan-drivers
```

On Apple Silicon macOS with Homebrew:

```sh
brew install sdl3 sdl3_image ffmpeg freetype shaderc pkg-config \
  molten-vk vulkan-loader
```

Then place the matching PC release at `./game/`, put `XMen2.exe` and the rest
of its install directly in the repository or in one immediate child directory,
or set `GAME_PC_DIR` in a gitignored `.env`. Run:

```sh
./run.sh
```

That command has no modes or arguments. It enters the locked `uv` environment,
validates the game revision, obtains the pinned redistributable dependencies,
prepares only native redistributable assets, builds, and launches the JIT
gameplay product. It does not analyze the executable or generate guest source,
objects, dispatch tables, or any derived guest-code artifact. Ghidra, ImageMagick,
a system Python environment, Wine, and pre-existing sibling checkouts are not
player prerequisites. Maintainer and diagnostic entry points live under
`tools/`; they are deliberately not commands of `run.sh`. The `re-harness`
checkout is maintainer-only and is not fetched by the player bootstrap.

## Asset-free continuous verification

GitHub Actions runs only repository-owned policy checks and native components
that do not need the game. It never receives a game install, an oracle prefix,
or a generated substitute for player-derived data. The workflow and its support
matrix are checked by `uv run --frozen python tools/ci.py policy --target
<target>`; action revisions are exact commits and Python/CMake/Ninja versions
come from the locked environment.

| Target | CI evidence | Gameplay product status |
|---|---|---|
| Linux x86-64 | policy + native/JIT component build and tests | JIT available; CI makes no asset-backed gameplay claim |
| Apple Silicon macOS | policy + platform-neutral native component build and tests | ARM64 JIT present; host/runtime and real-title qualification pending |
| Windows x86-64 | policy + llvm-mingw native/JIT component build and tests | x86-64 JIT and host boundaries built with llvm-mingw; boots under Wine, native Windows qualification pending |
| Android ARM64 | policy + arm64 APK assembly | ARM64 JIT present; emulator boot/gameplay and device qualification pending |
| Web (WASM + PWA) | policy + measured wasm32 portability with denominators | Browser package build/deployment is in progress; real-title browser execution remains a separate qualification gate (docs/web-release.md) |

The Android job deliberately does not compile an APK around a placeholder font
ratio, and the macOS job does not use the test interpreter as a substitute JIT.
Local asset-backed verification remains the release authority.

## Packages

Maintainers can create the AppImage after building the native target with:

```sh
uv run --frozen python tools/package_appimage.py \
  --linuxdeploy <linuxdeploy.AppImage> \
  --appimagetool <appimagetool.AppImage> \
  --patchelf <patchelf-0.19-or-newer>
```

`linuxdeploy` and `appimagetool` must be available; the output is written to
`build/release/X-Men-Legends-II-x86_64.AppImage`.

The Android APK has the same no-terminal setup rule. Its setup/package shell can
be assembled for development with
`uv run --frozen python tools/build_android.py` after selecting the Android SDK
and NDK, a supported JDK, and the release signing inputs documented in
[`docs/android-release.md`](android-release.md). Its Browse screen uses SAF, stages a ZIP or install folder into
app-private storage only after the complete PC install validates, and supplies
the same Lucent user-data root used for saves/configuration.

## Sources

- **PC build** (`$GAME_PC_DIR`): `XMen2.exe` (2.61 MB) + 16 `libIG*.dll` + `cgD3D8.dll` /
  `cg.dll` / `libMovie.dll` — **6.47 MB of x86 machine code total**, consumed directly by
  the runtime JIT rather than emitted into the build. Much of the gameplay is data-driven
  (`Data/*.XMLB` = compressed XML, `Data/*.engb` = Enbaya,
  `Scripts/` Lua, `Conversations/`, `missions/`, `entities/`, `Maps/`).
- **Xbox ISO** (`$XBOX_ISO`): `default.xbe` (5.7 MB) plus its packages — the
  ground truth for the Xbox release's controller defaults and controller UI.
  No Xbox asset is shipped by this repository; prompt art is this port's SVG.
- **Alchemy 5.0 Kit** (archive.org `alchemy-kit_202309`, 152 MB): engine source + docs.
  The architectural Rosetta stone. XML2 ships Alchemy 3.2; 5.0 assets are version-
  incompatible but the engine architecture (igCore/igDisplay class model, IGB format,
  file-package system, DLL boundary) is directly analogous.

`shared/alchemy` provides partial native IGB/image/mesh/raster/Enbaya and input
libraries plus XMLB/ARK tools. `x2native` now links its neutral
`alchemy::input` target and publishes the same latched controller sample through
a title-owned `igControllerManager` adapter while retaining DirectInput as an
A/B oracle. This establishes the dependency and conformance seam; real-game
callback/hotplug evidence is still required before the retained concrete path
can be removed. MUA remains deferred until every X-Men 2 goal is verified, then
migrates to the proven engine without a gameplay rewrite.

The durable outcomes are in
[`docs/project-goals.md`](project-goals.md); factual capability coverage,
gaps and the current focus are in
[`docs/project-state.md`](project-state.md).

## Verification

- **Oracle**: the original PC build under Wine. `tools/run_shim.py <rundir>` runs it
  headless on Xvfb and captures a frame; `scratch/run/stock` is the unmodified
  reference and `scratch/run/proxy` swaps in our DLL. Both are symlink farms — the
  real game install is never modified.
- **Notes**: search `docs/` with `rg` before re-deriving anything.

## Progress tracking

Current status is owned by [`docs/project-state.md`](project-state.md).
[`docs/codemap.md`](codemap.md) maps responsibility and placement only;
[`docs/re-frontier.md`](re-frontier.md) orders binary-grounded RE work and
names shortcut debt. `uv run --frozen python tools/re_frontier.py next` is the
executable view.

## Reference materials (M1)

- **Alchemy 5.0 Kit** at `scratch/ref/alchemy5/Alchemy50/` (gitignored; re-download from
  archive.org `alchemy-kit_202309` if lost). Contents:
  - `include/` — **full engine header suite** (igCore/igDisplay/igSg/igGfx/...). Verified:
    `igController::BUTTONS`, `igControllerManager::initializeControllers` match the XML2
    `libIGDisplay.dll` binary exactly → Alchemy 3.2 class API ≡ 5.0 headers.
  - `DirectX9/lib/` — prebuilt Alchemy 5.0 engine DLLs (reference behavior).
  - `sources/` — app source only (insight/viewer/libMovie/animationProducer), NOT the
    engine core source.
  - `bin/` — tools: `igen.exe`, `igbTypes.exe`, `sgOptimizer.exe`, `lua.exe`, `eventTracker.exe`.
  - `docs/` — PDFs (GettingStarted, UsersGuide).
  - `.igo` files beside headers are compiled meta-object descriptors (serialization schema).
- **raven-formats** (nikita488, MIT) at `tools/raven-formats/` — Python XMLB/engb/fb/zsnd
  read+write. Installed with `pip install -e tools/raven-formats`; CLI: `python3 -m raven_formats.xmlb -d in out`. Verified on PC `Data/colors.XMLB`, `herostat.engb/XMLB`.
- XMLB vs engb are the same format; engb uses global `@DATA@...` string-pool refs, XMLB
  inlines strings. Both decompile to identical XML modulo those refs.
- Community: XMLBCUI (old compiler), alchemymarvel.miraheze.org wiki, serptools IGB docs,
  igb-blender addon, `EthanReed517/XML2-Ultimate-Patch`.

## Conventions

- Repo root is CWD for all work. Machine-specific paths live only in `.env`
  (gitignored), template in `.env.example`.
- Transient run artifacts go to gitignored `scratch/`; compiler outputs,
  generated assets, dependencies, and packages go to gitignored `build/`.
  Nothing uses `/tmp`.
- RE scripts in `tools/`; Ghidra project in `build/ghidra/`.
- `tools/pe.py` reads PE32 exports/imports/sections and generates proxy `.def`
  files; `tools/run_shim.py` runs the game headless for A/B comparison.
- No copyrighted game assets committed to git; they stay in the game dirs referenced
  by `.env`.

