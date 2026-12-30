---
id: 267
title: A new look for the setup screens
status: in-progress
created: 2026-12-26
---

# A new look for the setup screens

Asked for on 2026-12-26 from the tablet. Neither setup screen is liked: not Android's own page (a white
page, small centred text, two grey buttons), and not the shared `setup-ui` screen the desktop builds use.

## Design

The user liked the drawing ([picture](0267-setup-look.webp)) on 2026-12-26 and would maybe have the same in all
their ports:

- One design for both. The game's own picture fills the screen (for this port, the sunset and pyramid of
  its icon) with its emblem on the left. The right side holds the state.
- A state is a short headline, one sentence, one filled button and at most one outlined one.
- States: add your game, choose the ZIP, this version won't work, copying (bar, amount, percent).
- CRC32 values are shown only behind "Show file details".
- Upright phones put the emblem above the text.

## Steps

1. `setup-ui`, with its owner: the layout, with the picture, emblem and accent colour given by each
   title, so every port gets its own look in the one layout.
2. Android's page (`XMen2SetupActivity`) to the same design.

## What the other ports need kept

- An unchanged build, and a finished look for a title with no picture (before setup a port has no game files to take
  one from).
- Room, on a small phone too, for a hint of several lines, a refusal's reason and progress lines that run for minutes.
- Cancel when the screen is opened again from the options; the data place row; `Placement::Adopt`.
- `View::choose` with the system's window, and the built-in list where there is none.
- Pad, keyboard, mouse and touch; safe areas; phone, tablet, Steam Deck and 21:9.
- The wording of the `log` lines and `offscreen`/`capture`, which input tests wait on.

Also asked for by avpe on 2026-12-29: an offscreen view does not start the gamepads, and the window stays hidden until its
first picture is drawn.

The list goes up from a drive's root to the list of drives on Windows since setup-ui 38dcec3.

## Seen

On 2026-12-29 in the real window on Linux, 1600x900: add your game, a refusal, the ZIP unpacking with its bar, and the game
starting by itself afterwards. The Windows version shows the same first screen under Wine. Android's four states (folder, ZIP, refusal, copying) were
drawn on this PC on 2026-12-30 with its own words at two phones' sizes and a tablet's: all text and buttons fit. Not seen:
that page on a device, with the system's pickers and the copy. The desktop window is always wide.

The user approved the look from these windows on 2026-12-29.
