#!/usr/bin/env python3
"""Makes the trailers from the takes (docs/plans/0244): cut.py OUT

Writes OUT/cut/trailer-landscape.mp4, trailer-portrait.mp4 and OUT/thumbnail.jpg. OUT/music.wav comes from music.py.
Run it as a turn of build_turn.py (--jobs 2 --memory 1100); trailer_cut.py's own turn runs inside it.
"""

from __future__ import annotations

import json
import subprocess
import sys
from pathlib import Path

from stage import SHARED

from trailer_cut import X264, ffmpeg

NAME = "X-Men Legends II"
FONT = "Adwaita-Sans-Black"
ORANGE = "#ffb45c"
PALE = "#e6dccf"
CARD = (("#ffffff", 46, "Windows, Linux, macOS, Android"), (ORANGE, 40, "github.com/SomeoneIsWorking/xmen2"),
        (PALE, 31, "Free. You need your own copy of the 2005 PC game"),
        (PALE, 27, "Game made by Raven Software, published by Activision"))
OUTPUT = [*X264, "-preset", "fast", "-crf", "8", "-pix_fmt", "yuv444p", "-c:a", "pcm_s16le"]
BEAT = 28.125
"""Frames of one beat at 128 a minute."""


def magick(*arguments: object) -> None:
    subprocess.run(["magick", *map(str, arguments)], check=True)


def eased(seconds: float) -> str:
    return f"(1-pow(1-min(1,max(0,t/{seconds})),3))"


def join_widths(out: Path) -> None:
    """4:3, 16:9 and 21:9 as one shot: black bars slide off, then the picture shrinks to show the rest."""
    first = (36, 330, 398)  # of each take
    second, third, end = round(6 * BEAT), round(11 * BEAT), round(16 * BEAT) + 4
    lengths = (second, third - second, end - third)
    takes = [f"[{i}:v]trim=start_frame={start}:end_frame={start + length},setpts=PTS-STARTPTS"
             for i, (start, length) in enumerate(zip(first, lengths, strict=True))]
    graph = [
        f"{takes[0]},pad=1920:1080:240:0:black,setsar=1[v0]",
        f"{takes[1]},setsar=1[full]",
        "color=black:s=240x1080:r=60,format=yuv444p,split[left][right]",
        f"[full][left]overlay=x='-240*{eased(0.45)}':y=0:shortest=1[half]",
        f"[half][right]overlay=x='1680+240*{eased(0.45)}':y=0:shortest=1[v1]",
        "color=black:s=1920x1080:r=60,format=yuv444p[black]",
        f"{takes[2]},setsar=1,scale=w='2*trunc((2560-640*{eased(0.6)})/2)':h='2*trunc((1080-270*{eased(0.6)})/2)'"
        ":eval=frame[small]",
        "[black][small]overlay=x='(W-w)/2':y='(H-h)/2':shortest=1:eval=frame[v2]"]
    for i, (start, length) in enumerate(zip(first, lengths, strict=True)):
        seconds = length / 60
        graph.append(f"[{i}:a]atrim=start={start / 60}:duration={seconds},asetpts=PTS-STARTPTS,aresample=48000,apad,"
                     f"atrim=0:{seconds},afade=t=in:d=0.01,afade=t=out:st={seconds - 0.02}:d=0.02[a{i}]")
    graph.append("[v0][a0][v1][a1][v2][a2]concat=n=3:v=1:a=1[v][a]")
    inputs = [part for width in (1440, 1920, 2560) for part in ("-i", str(out / f"wide-{width}.mov"))]
    ffmpeg(*inputs, "-filter_complex", ";".join(graph), "-map", "[v]", "-map", "[a]", "-r", "60", *OUTPUT, str(out / "wide.mov"))


def draw_fingers(out: Path) -> None:
    dot = out / "finger.png"
    magick("-size", "132x132", "xc:none", "-fill", "#ffffff66", "-stroke", "#ffffffee", "-strokewidth", 5,
           "-draw", "circle 66,66 66,8", dot)
    fingers = json.loads((out / "touch.json").read_text())
    graph, last = [f"[1:v]split={len(fingers)}" + "".join(f"[f{i}]" for i in range(len(fingers)))], "[0:v]"
    for i, (down, up, x, y, to_x, to_y) in enumerate(fingers):
        part = f"min(1,max(0,(t-{down})/{max(0.05, (up - down) / 2)}))"
        graph.append(f"{last}[f{i}]overlay=x='{x}+({to_x - x})*{part}-66':y='{y}+({to_y - y})*{part}-66'"
                     f":enable='between(t,{down},{max(up, down + 0.2)})'[o{i}]")
        last = f"[o{i}]"
    ffmpeg("-i", str(out / "touch.mov"), "-i", str(dot), "-filter_complex", ";".join(graph), "-map", last, "-map", "0:a",
           "-r", "60", *OUTPUT, str(out / "touch-fingers.mov"))


def still(out: Path, take: str, frame: int) -> Path:
    picture = out / f"{take}-{frame}.png"
    ffmpeg("-i", str(out / f"{take}.mov"), "-vf", f"select=eq(n\\,{frame})", "-frames:v", "1", str(picture))
    return picture


def make_card(out: Path, shape: str, size: tuple[int, int], top: int, scale: float) -> None:
    picture = out / f"card-{shape}.png"
    side = "x".join(map(str, size))
    lines = [("#ffffff", 118, NAME, top), (ORANGE, 44, "Rise of Apocalypse, playable natively today", top + 150)]
    lines += [(colour, points, text, top + 330 + 84 * i) for i, (colour, points, text) in enumerate(CARD)]
    text = [part for colour, points, words, y in lines
            for part in ("-fill", colour, "-pointsize", round(points * scale), "-annotate", f"+0+{y}", words)]
    magick(still(out, "four", 120), "-resize", side + "^", "-gravity", "center", "-extent", side, "-blur", "0x14",
           "-modulate", "42,80", "-font", FONT, "-gravity", "north", *text, picture)
    ffmpeg("-loop", "1", "-framerate", "60", "-i", str(picture), "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo",
           "-t", "6", *OUTPUT, str(out / f"card-{shape}.mov"))


def make_thumbnail(out: Path) -> None:
    magick(still(out, "four", 60), "-crop", "1400x788+160+90", "+repage", "-resize", "1280x720!", "-modulate", "108,115",
           "(", "-size", "1280x300", "gradient:#00000000-#140400f2", ")", "-gravity", "south", "-composite",
           "-font", FONT, "-gravity", "southwest", "-fill", "white", "-pointsize", 100,
           "-stroke", "#140400", "-strokewidth", 8, "-annotate", "+48+96", NAME, "-stroke", "none", "-annotate", "+48+96", NAME,
           "-fill", ORANGE, "-pointsize", 42, "-annotate", "+52+42", CARD[0][2], "-quality", 92, out / "thumbnail.jpg")


def main() -> int:
    out = Path(sys.argv[1]).resolve()
    join_widths(out)
    draw_fingers(out)
    make_card(out, "landscape", (1920, 1080), 250, 1)
    make_card(out, "portrait", (1080, 1920), 620, 0.85)
    make_thumbnail(out)
    spec = json.loads(Path(__file__).with_name("shots.json").read_text())
    spec["music"] = str(out / "music.wav")
    for shot in spec["shots"]:
        for part in (shot, shot.get("wipe", {}), *shot.get("panels", [])):
            if "src" in part:
                part["src"] = str(out / part["src"])
    for shape in ("landscape", "portrait"):
        spec["card"][shape] = str(out / f"card-{shape}.mov")
    (out / "shots.json").write_text(json.dumps(spec, indent=1))
    subprocess.run([sys.executable, str(SHARED / "trailer_cut.py"), str(out / "shots.json"), str(out / "cut")], check=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
