---
id: 267
title: A new look for the setup screens
status: planned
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
