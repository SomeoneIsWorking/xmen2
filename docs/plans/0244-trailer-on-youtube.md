---
id: 244
title: A trailer of the port's features on the SomeoneIsWorking YouTube channel
status: done
created: 2026-12-23
---

One of the port trailers asked for on 2026-12-23: 30 to 45 seconds in landscape and an upright Short, about what the port
adds. It may be posted without being watched first. Only what the release really has, and only what is clear on screen.

## Shots

| Feature | How it is shown |
| --- | --- |
| Widescreen and ultrawide | One fight in 4:3, 16:9 and 21:9, the picture widening between them |
| Four players on one screen | Four controllers in one fight |
| Playing online by code | The Play Online page with the code copied, then both screens of one online game |
| Touch controls | Fingers on the buttons |
| Shadows | The same moment without and with them, a line drawn across |
| Controllers | The Buttons page, a button being changed |
| Platforms | The end card, with the address and the game's makers |

Left out: button pictures of PlayStation and Nintendo controllers, which the port does not have (plan 0215), 60 fps, which
a video cannot prove, and the game's music, films, voices and logo, which are not the port's to show.

## How it is made

- re-harness `tools/film_slow.py` films the game with its clock slowed, no window and no sound played, and stands in for
  the controllers. `tools/trailer_cut.py` cuts the takes to the music.
- The music is the trailer's own, made by a script. The game runs with its music at 0.
- Online: two copies in two networks of their own, joined through the main menu's Join row. Enemies there are the level's
  own: anything spawned on one side ends the session.

## Published on 2026-12-24

- Landscape, 37 seconds: <https://youtu.be/zT0wkrm-hsw>
- Upright Short: <https://youtube.com/shorts/3UNWPqdH27A>

YouTube's copyright check found nothing in either. All shots are v0.5.9. The README's Showcase opens with it, and its
pictures come from the same takes.
