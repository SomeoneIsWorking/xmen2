# X-Men Legends II

This is the 2005 PC game *X-Men Legends II: Rise of Apocalypse*, playable natively on Linux,
Windows, macOS and Android, with controllers, touch screens and today's displays supported
properly.

**You need your own installed copy of the 2005 PC release.** The downloads contain no part of the
game; they ask for your copy on the first start and leave it unchanged.

**[Download the latest release](https://github.com/SomeoneIsWorking/xmen2/releases/latest)**

## Showcase

[![Watch the trailer](docs/screenshots/trailer.webp)](https://youtu.be/zT0wkrm-hsw)

*[Watch the trailer](https://youtu.be/zT0wkrm-hsw) (37 seconds), or its [upright version](https://youtube.com/shorts/3UNWPqdH27A) for phones.*

![A fight in the jungle on an ultrawide screen](docs/screenshots/ultrawide.webp)

*Ultrawide: more of the level is in view, and nothing is stretched.*

![Both screens of one online game](docs/screenshots/online.webp)

*Both screens of one online game.*

| | |
|---|---|
| ![Four players in one fight](docs/screenshots/four-players.webp) *Four players on one screen* | ![Touch controls](docs/screenshots/touch-controls.webp) *Touch controls* |
| ![The same street without and with shadows](docs/screenshots/shadows.webp) *Without the shadows and with them* | ![The Buttons page of the Options menu](docs/screenshots/buttons.webp) *Buttons can be changed for each player* |

## Start playing

1. Download the file for your system from the
   [latest release](https://github.com/SomeoneIsWorking/xmen2/releases/latest).
2. Start it:

| System | File | How |
|---|---|---|
| Linux (x86-64) | `X-Men-Legends-II-x86_64.AppImage` | Mark it executable and open it |
| Windows 10 or later (x86-64) | `X-Men-Legends-II-windows-x86_64.zip` | Unzip it anywhere and run `X-Men Legends II.exe` |
| macOS 15 or later (Apple Silicon) | `X-Men-Legends-II-macos-arm64.zip` | Unzip it and open the app. macOS blocks it the first time: open System Settings > Privacy & Security and press **Open Anyway** |
| Android (ARM64) | `X-Men-Legends-II-arm64-v8a.apk` | Install the APK |

3. Press **Choose XMen2.exe or a ZIP** and pick the `XMen2.exe` of the installed game or a ZIP of its
   folder, or **Choose the folder**. It is remembered from then on. On Android, choose a folder for the game
   first, then the ZIP, which is unpacked there.

A graphics card or phone with Vulkan is needed (macOS uses its own Metal).
[RecompLauncher](https://recomplauncher.com) can also set up the desktop downloads. Started from
there, the game keeps its saves and settings in the launcher's folder and begins with a copy of
the saves you already have.
On Windows, saves of the original game are copied from Documents when the port has none of its own.

### Accepted game files

The port is made for this copy of the game. Compare the CRC32 of your own file to see whether you
have the same one. Setup refuses another version of the game and shows its CRC32:

| File | Size in bytes | CRC32 |
|---|---|---|
| XMen2.exe of the 2005 PC release | 3,129,344 | `38335BCF` |

## What the port adds

- **Widescreen and ultrawide**, at any resolution, windowed, borderless or full screen, with sharp text. The picture
  follows the window when you resize it.
- **Online play again.** The 2005 servers are gone, so friends join with a code from Play Online, and
  games on the same network find each other from the main menu.
- **Touch controls** on any touch screen, in the game's own style. They appear when a finger is
  playing and leave when a controller or keyboard is.
- **Controllers that just work**: plug one in at any time, up to four players on one screen. Press Start
  on it during play to join or to go on as player 1, or choose who plays with what in Options > Controls >
  Devices. Triggers act as two separate buttons, LT calls the allies, and the button
  pictures are those of the controller in use: Xbox, PlayStation, Nintendo or Steam Deck. Button Art in Options > Controls chooses
  between two sets of them.
- **Shadows** cast by the characters and the level.
- **A brightness slider** in Options > Video.
- **Anti-aliasing**, 2x to 8x, for models and for leaves and fences, and Smooth Textures for the lines painted in
  textures as well. Off until chosen in Options > Video.
- **New Options pages** in the game's own art, for sound, video, camera, HUD, controls and
  gameplay. Keys and controller buttons can be changed for each player.
- **Mods for the 2005 game**: Options > Mods > Add a Mod takes the ZIP or 7z as it was downloaded, and the
  mod is in the next game that is started or loaded. Each can be turned off again, and the installed game stays as it is. Several mods
  unpacked into one folder can be added at once with Add a Folder. Mods that
  add heroes (up to 21) or costumes, or change how the game looks, work; mods that change `XMen2.exe` do not.
  A friend who joins an online game is asked whether to copy the host's mods, and then plays with the same ones.
- **Twice the room for gear**: 40 pieces carried and 120 in the stash.
- **The map zooms**: mouse wheel, right stick, or two fingers.
- **Autosaves** on reaching an extraction point, five of them, listed in Load Game.
- **The team catches up while you stand still**, also where there is no way to walk, as at a drop.
- **Extraction points restore the team**, free or for money. Off gives the 2005 rule.
- **Cutscenes and conversations can be skipped.** A conversation stops at your next choice.
- **A loading bar** when the game starts and when a level loads.
- **The game updates itself** on a computer: the main menu says when a new version is out, and
  Options > Updates shows what is new and installs it. The automatic look can be turned off.
- **Bug reports from inside the game**: press **F8**, write what went wrong, and a folder with the
  picture, the last 15 seconds, the log and your save is made for you to send. The recording can be left out.

## Playing with others

- **With a code**: one player chooses Play Online > Ready > Friend Code and sends the copied code to a friend,
  who copies it and chooses Join by Code there. Then the first player chooses Host Game; the friend joins by
  itself. Only someone you gave your code to can reach your game.
- **From openSU** (Linux): host or join in [openSU](https://github.com/SomeoneIsWorking/opensu)'s own menu. The host's newest
  save opens at once, and the friend comes into it.
- **On the same network**: anyone on it can see and join your game. To allow friends with a code
  only, turn off Options > Gameplay > LAN Games.

The people you play with can see your internet address, and two players who are both behind strict
routers cannot connect.

The game's own network code is from 2005. The port keeps what other players send away from your
files and the rest of your computer; keep it up to date before playing online.

## Known problems

- **Android**: big fights still dip on phones, and on some tablets the first start and level loads
  take half a minute or more.
- **Windows**: it is checked under Wine on Linux, not on a Windows PC. If something goes wrong there,
  please send a report.
- **macOS**: the game has only been played by a test script on an M2 Mac, without a window, sound or a
  controller. The app is not notarised, so macOS blocks it until you allow it as described above.
- A dropped item can sometimes be picked up without being visible.
- A rare crash can happen when many enemies die at once.

Report a problem under [Issues](https://github.com/SomeoneIsWorking/xmen2/issues), with the F8
report's folder when there is one.

## For developers

Building from source, how the port works and how it is checked: [docs/development.md](docs/development.md).
What works and what is missing: [docs/project-state.md](docs/project-state.md).

## Credits

Contributors whose changes are in this port:
- [Tiago (tiagomzlima)](https://github.com/tiagomzlima) — derived menus written
  through a `.part` file, so Android's Options shows the port's rows; the Skills
  tab's rank boxes kept in the retail font; the Options wait crash when a setting
  is applied in a level (#5); stable ids for pads without a serial, and a
  connecting pad taking a vacant player (#6).
- [TheRyanMonty](https://github.com/TheRyanMonty) — binary file opens on Windows
  (#10); native Win32 condition variables and a wider frame-limiter spin margin
  on Windows (#11).

Button pictures: [Kenney](https://kenney.nl)'s Input Prompts (CC0). The Outlined set is this project's own. The PlayStation
and Switch Pro controllers in Options are made from Joey Yakimowich-Payne's drawings in
[switch-pico](https://github.com/jyapayne/switch-pico) (MIT).

Built with AI assistance (Claude and other LLMs).

## Rights

X-Men Legends II: Rise of Apocalypse is © Activision, developed by Raven Software and Vicarious
Visions. Marvel and X-Men are trademarks of Marvel Characters, Inc. This project is unaffiliated
with, and unendorsed by, any of them. The MIT licence in [`LICENSE`](LICENSE) covers this
repository's own code only and makes no claim over the game.
