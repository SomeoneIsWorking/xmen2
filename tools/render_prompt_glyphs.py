#!/usr/bin/env python3
"""Rasterise the shared prompt SVGs into a PORT-OWNED atlas header.

    python3 tools/render_prompt_glyphs.py <out-header> <out-atlas-png> <out-picture-folder>
    python3 tools/render_prompt_glyphs.py --selftest

This is the build-time half of the renderer-side prompt feature: the game's
fonts stay untouched, and the port draws its own controller/keycap art at the
text-renderer override (src/native/prompt_glyph_draw.cpp). The art comes from
the shared `port-assets` sets named by assets/buttons/glyphs.json -- the same
manifest and the recovered metric semantics (18px design cell, advances
19 / 4 / 4), so the label composition in
prompt_labels.cpp keeps its exact meaning. What changes is WHO owns the pixels:
an atlas of this repo's own, never a patched copy of a shipped font.

The atlas holds every look side by side: each art (Kenney's Input Prompts and
the outlined sets) for each make of controller. Kenney's marks are holes in a
flat shape, so each of those pictures lies on a dark ground with a thin rim and
reads on any background.

A keyboard key is lettered on a cap: a three-slice frame whose straight middle
stretches to the width the game's text layout reserved, and the binding's name
in the shared typeface at runtime (src/native/keycap_labels.cpp), because the
game localizes key names. The outlined cap is the shared keyboard set's; the
flat one is drawn here in the shape of Kenney's keys, for the keys the pack has
no picture of. Those it has are whole pictures. No pixel of a key comes from a
game font.

The atlas is rasterised at 4x supersample so a glyph stays crisp when the
runtime draws it larger than 18 design pixels (the AUTO text scale is 2.64 at
2160p on this install).
"""

from __future__ import annotations

import argparse
from io import BytesIO
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
from xml.etree import ElementTree

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))

from pad_glyph_manifest import (ARTS, ICON_CODEPOINTS, ICONS,    # noqa: E402
                                KEY_PICTURES, KEYCAP_CODEPOINTS,
                                KEYCAP_PARTS, MAKES, PAD_ICONS,
                                RETAIL_FONT_CODEPOINTS,
                                draw_keyboard, key_picture_paths,
                                keycap_svg_path, looks, picture_paths,
                                shared_source_paths,
                                svg_paths)

from PIL import Image, ImageChops, ImageDraw, ImageFilter        # noqa: E402
from resvg_py import svg_to_bytes                                # noqa: E402

# Design units are FONT PIXELS: the shipped pack's cell and advances, which
# prompt_labels.cpp's composition was verified against (#91).  The shared SVG
# raster remains an 18px source cell, but controller art uses the whole 19px
# footprint already reserved by its advance.  Keeping those two concepts in
# one CELL constant made the native quad unnecessarily smaller without buying
# any layout spacing: the pen already moves by PAD_ADVANCE.  Keycap edges
# keep their recovered widths: they carry LAYOUT ONLY, the margin either side
# of the binding's name, and draw nothing themselves.  At run time a font's
# design pixel is its capital height / SOURCE_CELL (prompt_glyph_metrics.cpp),
# so 18 design pixels are exactly the capitals of the text beside a prompt.
SOURCE_CELL = 18
PAD_ADVANCE = SOURCE_CELL + 1
PAD_DRAW_SIZE = PAD_ADVANCE
# A whole key's room is its codepoint and the two digits that say which: about
# as wide as the picture, which is centred over the three.
KEYCAP_METRICS = {"left": (5, 4), "right": (5, 4), "picture": (1, 1)}
SS = 4                       # raster supersample per design pixel
# The shared cap's box height in its own units; rasterised SOURCE_CELL design
# pixels tall at SS, one unit is one atlas pixel.
CAP_UNITS = draw_keyboard().CAP_UNITS
if CAP_UNITS != SOURCE_CELL * SS:
    raise SystemExit(f"REFUSING: the shared cap is {CAP_UNITS} units tall; the "
                     f"frame slices assume one unit per atlas pixel "
                     f"({SOURCE_CELL * SS})")
# The frame's slices, in cap units: each rounded end (its 5-unit inset, 10-unit
# radius and half the 5-unit stroke fit in 16) and one straight column of the
# middle, which is what stretches.
CAP_EDGE_UNITS = 16
# How much taller than the capitals beside it a key's cap stands, so its
# letters sit inside a key rather than the key inside the line of text.  The
# cell is then sized from the rows the rasterised cap actually covers.
KEYCAP_BODY_OVER_CAPS = 1.25
CAP_MIDDLE_UNITS = 4
KEYCAP_FRAME = ("left", "middle", "right")

# Kenney's glyphs fill 48 of their box's 64 units. A pad's button shows these
# many of them, so that it fills its cell as an outlined one does; a key so many
# that it stands as tall as a cap's body.
KENNEY = "kenney"
KENNEY_BOX = 64
KENNEY_PAD_UNITS = 53
KENNEY_CAP_BODY = 62
KENNEY_KEY_UNITS = 48 * CAP_UNITS / KENNEY_CAP_BODY
KENNEY_GROUND = "#1C1C22"
# The ground's rim round the shape, in the box's units, and how much finer the
# picture is drawn before it is brought to its size.
KENNEY_RIM = 1.5
KENNEY_DETAIL = 4
KENNEY_CAP_WIDTH = 180

ATLAS_W = 1024
# The controller picture has a sheet of its own, since it is drawn many times an
# icon's size and with mip levels: each piece starts and ends on a multiple of
# the coarsest level's texel, with one such texel clear around it.
PICTURE_W = 960
PICTURE_LEVELS = 4
PICTURE_TEXEL = 1 << (PICTURE_LEVELS - 1)


def kenney_drawn(src: Path, side: int) -> Image.Image:
    return Image.frombytes("RGBA", (side, side),
                           rasterise_svg(None, src, side, str(src), side))


def kenney_units(src: Path) -> float:
    """How much of the box shows all of a glyph and its rim."""
    box = kenney_drawn(src, KENNEY_BOX).getchannel("A").getbbox()
    middle = KENNEY_BOX / 2
    return 2 * (max(middle - min(box[:2]), max(box[2:]) - middle) + KENNEY_RIM)


def kenney_icon_units(icons: dict[str, Path]) -> dict[str, float]:
    """The part of the box each icon shows: the same for all of the sticks,
    which reach further out than the buttons, so that they are one size."""
    sticks = [name for name in icons if name.startswith(("ls", "rs"))]
    widest = max(kenney_units(icons[name]) for name in sticks)
    return {name: max(widest, KENNEY_PAD_UNITS) if name in sticks
            else KENNEY_PAD_UNITS for name in icons}


def kenney_ground(drawn: Image.Image, src: Path) -> Image.Image:
    """The glyph's shape with its holes filled, grown by the rim."""
    # What lies outside is found on a small copy and brought back a little
    # larger, so that only the fine picture draws the edge.
    small = kenney_drawn(src, 2 * KENNEY_BOX).getchannel("A").point(
        lambda a: 255 if a > 127 else 0)
    ImageDraw.floodfill(small, (0, 0), 128)
    outside = small.point(lambda a: 255 if a == 128 else 0).filter(
        ImageFilter.MaxFilter(3)).resize(drawn.size, Image.Resampling.NEAREST)
    shape = drawn.getchannel("A").point(lambda a: 255 if a > 127 else 0)
    filled = ImageChops.lighter(shape, ImageChops.invert(outside))
    rim = 2 * round(KENNEY_RIM * drawn.width / KENNEY_BOX) + 1
    ground = Image.new("RGBA", drawn.size, KENNEY_GROUND)
    ground.putalpha(filled.filter(ImageFilter.MaxFilter(rim)))
    return ground


def rasterise_kenney(src: Path, units: float, side: int) -> bytes:
    """The middle `units` of one of Kenney's glyphs on its dark ground."""
    fine = side * KENNEY_DETAIL
    whole = round(fine * KENNEY_BOX / units)
    whole += (whole - fine) % 2
    drawn = kenney_drawn(src, whole)
    ground = kenney_ground(drawn, src)
    ground.alpha_composite(drawn)
    edge = (whole - fine) // 2
    # Premultiplied while it shrinks, so the rim's clear side adds no black.
    return (ground.crop((edge, edge, edge + fine, edge + fine)).convert("RGBa")
            .resize((side, side), Image.Resampling.BOX).convert("RGBA")
            .tobytes())


def kenney_cap() -> str:
    """A blank key in the shape of Kenney's, for the names the pack lacks."""
    edge = (CAP_UNITS - KENNEY_CAP_BODY) / 2
    rim = KENNEY_RIM * KENNEY_CAP_BODY / 48
    radius = 8 * KENNEY_CAP_BODY / 48

    def rect(at: float, corner: float, fill: str) -> str:
        return (f'<rect x="{at:g}" y="{at:g}" '
                f'width="{KENNEY_CAP_WIDTH - 2 * at:g}" '
                f'height="{CAP_UNITS - 2 * at:g}" rx="{corner:g}" '
                f'fill="{fill}"/>')
    return (f'<svg xmlns="http://www.w3.org/2000/svg" '
            f'viewBox="0 0 {KENNEY_CAP_WIDTH} {CAP_UNITS}">'
            + rect(edge - rim, radius + rim, KENNEY_GROUND)
            + rect(edge, radius, "#FFFFFF") + "</svg>")


def rasterise_icons(art: str, make: str, side: int) -> dict[str, bytes]:
    """One look's icons, each `side` x `side` RGBA bytes."""
    paths = dict(zip(PAD_ICONS, svg_paths(art, make), strict=True))
    if art == KENNEY:
        units = kenney_icon_units(paths)
        return {name: rasterise_kenney(path, units[name], side)
                for name, path in paths.items()}
    return {name: rasterise_svg(None, path, side, str(path), side)
            for name, path in paths.items()}


def aligned(value: int) -> int:
    return -(-value // PICTURE_TEXEL) * PICTURE_TEXEL


def build_pictures() -> dict[str, tuple[Image.Image, list[dict]]]:
    """Each make's sheet and pieces, every sheet as high as the highest."""
    built = {make: build_picture(make) for make in MAKES}
    tallest = max(sheet.height for sheet, _ in built.values())
    for make, (sheet, pieces) in built.items():
        filled = Image.new("RGBA", (sheet.width, tallest))
        filled.paste(sheet)
        built[make] = (filled, pieces)
    return built


def picture_file(make: str) -> str:
    return f"controller_picture_{make}.png"


def build_picture(make: str) -> tuple[Image.Image, list[dict]]:
    """A make's picture's sheet and its pieces: the picture, then each icon's
    lit layer cut to the pixels it covers. `at` is where a piece lies on the
    picture, as shares of it from its top left."""
    paths = picture_paths(make)
    box = ElementTree.parse(paths[0]).getroot().get("viewBox", "").split()
    width = PICTURE_W
    height = round(width * float(box[3]) / float(box[2]))
    pieces: list[tuple[str, Image.Image, tuple[int, int, int, int]]] = []
    for name, path in zip(["picture", *PAD_ICONS], paths, strict=True):
        image = Image.frombytes("RGBA", (width, height), rasterise_svg(
            None, path, width, str(path), height))
        cut = (0, 0, width, height)
        if name != "picture":
            left, top, right, bottom = image.getchannel("A").getbbox()
            cut = (left // PICTURE_TEXEL * PICTURE_TEXEL,
                   top // PICTURE_TEXEL * PICTURE_TEXEL,
                   aligned(right), aligned(bottom))
        pieces.append((name, image.crop(cut), cut))
    # Tallest first keeps the rows full; the table stays in icon order.
    order = sorted(range(len(pieces)), key=lambda i: -pieces[i][1].height)
    spot: dict[int, tuple[int, int]] = {}
    sheet_w = width + 2 * PICTURE_TEXEL
    x = y = PICTURE_TEXEL
    row = 0
    for i in order:
        w, h = pieces[i][1].size
        if x + w + PICTURE_TEXEL > sheet_w:
            x, y, row = PICTURE_TEXEL, y + row + PICTURE_TEXEL, 0
        spot[i] = (x, y)
        x += w + PICTURE_TEXEL
        row = max(row, h)
    sheet_h = y + row + PICTURE_TEXEL
    sheet = Image.new("RGBA", (sheet_w, sheet_h))
    entries = []
    for i, (name, image, cut) in enumerate(pieces):
        sheet.paste(image, spot[i])
        entries.append({"name": name, "x": spot[i][0], "y": spot[i][1],
                        "w": image.width, "h": image.height,
                        "at": (cut[0] / width, cut[1] / height,
                               cut[2] / width, cut[3] / height)})
    return sheet, entries


def rasterise_svg(svg: str | None, path: Path | None, width: int,
                  what: str, height: int = SOURCE_CELL * SS) -> bytes:
    """One SVG -> RGBA bytes, `width` x `height`; refuses a blank."""
    try:
        png = svg_to_bytes(svg_string=svg, svg_path=str(path) if path else None,
                           width=width, height=height)
        with Image.open(BytesIO(png)) as image:
            image.load()
            if image.size != (width, height):
                raise ValueError("renderer returned %dx%d" % image.size)
            pixels = image.convert("RGBA").tobytes()
    except Exception as error:
        raise SystemExit(f"REFUSING: rasterising {what} failed: {error}") from error
    if not any(pixels[at + 3] > 8 for at in range(0, len(pixels), 4)):
        raise SystemExit(f"REFUSING: {what} rasterised fully transparent -- "
                         "it would publish a blank prompt.")
    return pixels


def columns(pixels: bytes, width: int, x0: int, w: int) -> bytes:
    """Columns x0..x0+w of a `width`-wide, SOURCE_CELL*SS-tall RGBA raster."""
    out = bytearray()
    for y in range(SOURCE_CELL * SS):
        start = (y * width + x0) * 4
        out.extend(pixels[start:start + w * 4])
    return bytes(out)


def rasterise_keycap_frame(src: Path | str) -> dict[str, bytes]:
    """A blank cap, a file or its SVG text -> its left end, one middle column,
    its right end.

    Drawn in the set's own colours: the letters over it are the set's too, so
    nothing has to be inverted for a game font to read on it."""
    height = SOURCE_CELL * SS
    text = src if isinstance(src, str) else src.read_text(encoding="utf-8")
    src = "drawn here" if isinstance(src, str) else src
    root = ElementTree.fromstring(text)
    units = float(root.get("viewBox", "0 0 0 0").split()[2])
    width = round(units * height / CAP_UNITS)
    if width < 2 * CAP_EDGE_UNITS + CAP_MIDDLE_UNITS:
        raise SystemExit(f"REFUSING: keycap {src} is {units:g} units wide, too "
                         "narrow for two rounded ends and a straight middle")
    pixels = rasterise_svg(text, None, width, f"keycap {src}")
    middle = (width - CAP_MIDDLE_UNITS) // 2
    frame = {"left": columns(pixels, width, 0, CAP_EDGE_UNITS),
             "middle": columns(pixels, width, middle, CAP_MIDDLE_UNITS),
             "right": columns(pixels, width, width - CAP_EDGE_UNITS,
                              CAP_EDGE_UNITS)}
    for name, piece in frame.items():
        if not any(piece[at + 3] > 8 for at in range(0, len(piece), 4)):
            raise SystemExit(f"REFUSING: keycap {src} {name!r} slice "
                             "rasterised fully transparent -- it would "
                             "publish a blank prompt piece.")
    return frame


def keycap_cell_height(middle: bytes) -> int:
    """The key cell's design height, from the rows the cap's body covers."""
    rows = SOURCE_CELL * SS
    stride = CAP_MIDDLE_UNITS * 4
    covered = [y for y in range(rows)
               if any(middle[y * stride + at + 3] > 8
                      for at in range(0, stride, 4))]
    body = covered[-1] - covered[0] + 1
    return round(SOURCE_CELL * KEYCAP_BODY_OVER_CAPS * rows / body)


def frame_u(e: dict, w: int) -> tuple[float, float]:
    """A frame slice's U span between its outer texel centres: a stretched
    slice sampled to its cell edge blends in the transparent atlas gap."""
    return (e["x"] + 0.5) / w, (e["x"] + e["w"] - 0.5) / w


def stretched_alpha(atlas: bytes, w: int, e: dict, width: int) -> list[int]:
    """Alpha along a slice's middle row drawn `width` pixels wide with linear
    filtering, the way the GPU samples it."""
    u0, u1 = frame_u(e, w)
    row = e["y"] + e["h"] // 2
    out = []
    for i in range(width):
        x = (u0 + (u1 - u0) * (i + 0.5) / width) * w - 0.5
        left = int(x // 1)
        t = x - left
        a = atlas[(row * w + left) * 4 + 3]
        b = atlas[(row * w + left + 1) * 4 + 3]
        out.append(round(a + (b - a) * t))
    return out


def keycap_frames() -> dict[str, dict[str, bytes]]:
    return {art: rasterise_keycap_frame(
        kenney_cap() if art == KENNEY else keycap_svg_path()) for art in ARTS}


def build() -> tuple[int, int, bytes, list[dict], dict[str, list[dict]]]:
    """Atlas pixels, one entry per published codepoint, in codepoint order, and
    the art: every look's icons, every art's cap and the whole keys."""
    frames = keycap_frames()

    cell = SOURCE_CELL * SS
    gap = SS                                   # one design pixel between cells
    cells: list[tuple[dict, bytes, int, int]] = []   # entry, pixels, w_ss, h_ss
    entries: list[dict] = []
    x, y, row_h = 0, 0, 0

    def place(w_ss: int, h_ss: int) -> tuple[int, int]:
        nonlocal x, y, row_h
        if x and x + w_ss > ATLAS_W:
            x, y, row_h = 0, y + row_h + gap, 0
        px, py = x, y
        x += w_ss + gap
        row_h = max(row_h, h_ss)
        return px, py

    extras: dict[str, list[dict]] = {"looks": [], "frames": [], "keys": []}

    def store(into: str, name: str, px: bytes, w_ss: int, **more: float) -> None:
        ax, ay = place(w_ss, cell)
        entry = {"name": name, "x": ax, "y": ay, "w": w_ss, "h": cell} | more
        extras[into].append(entry)
        cells.append((entry, px, w_ss, cell))

    for art, make in looks():
        for icon, px in rasterise_icons(art, make, cell).items():
            store("looks", f"{art} {make} {icon}", px, cell)
    for (glyph, _, _), path in zip(KEY_PICTURES, key_picture_paths(), strict=True):
        store("keys", glyph,
              rasterise_kenney(path, KENNEY_KEY_UNITS, cell), cell)
    for name, code in zip(PAD_ICONS, ICON_CODEPOINTS, strict=False):
        entries.append({"name": name, "code": code, "design_w": PAD_DRAW_SIZE,
                        "design_h": PAD_DRAW_SIZE, "advance": PAD_ADVANCE})
    # The picture's glyph lays out as an icon and draws from its own sheet.
    entries.append({"name": ICONS[-1], "code": ICON_CODEPOINTS[-1],
                    "design_w": PAD_DRAW_SIZE, "design_h": PAD_DRAW_SIZE,
                    "advance": PAD_ADVANCE})
    key_h = keycap_cell_height(frames["outlined"]["middle"])
    for index, name in enumerate(KEYCAP_PARTS):
        # Layout only: the key is drawn whole over the span these reserve.
        design_w, advance = KEYCAP_METRICS[name]
        entries.append({"name": "keycap_" + name,
                        "code": KEYCAP_CODEPOINTS[index],
                        "design_w": design_w, "design_h": key_h,
                        "advance": advance})
    for art in ARTS:
        for name in KEYCAP_FRAME:
            w = CAP_EDGE_UNITS if name != "middle" else CAP_MIDDLE_UNITS
            store("frames", f"{art} {name}", frames[art][name], w,
                  design_w=w / SS)

    atlas_h = y + row_h
    atlas = bytearray(ATLAS_W * atlas_h * 4)
    for entry, px, aw, ah in cells:
        for row in range(ah):
            src_at = (row * aw) * 4
            dst_at = ((entry["y"] + row) * ATLAS_W + entry["x"]) * 4
            atlas[dst_at:dst_at + aw * 4] = px[src_at:src_at + aw * 4]
    return ATLAS_W, atlas_h, bytes(atlas), entries, extras


def with_gaps(entries: list[dict]) -> list[dict]:
    """One cell per byte of the published run; skipped retail bytes are empty."""
    by_code = {e["code"]: e for e in entries}
    first, last = entries[0]["code"], entries[-1]["code"]
    return [by_code.get(code, {"name": "retail font", "code": code,
                               "published": False})
            for code in range(first, last + 1)]


def emit_header(out: Path, atlas_png: Path, pictures_dir: Path) -> tuple[int, int, int]:
    """Write the production header and every sheet; the atlas summary."""
    w, h, atlas, entries, extras = build()
    entries = with_gaps(entries)
    pictures = build_pictures()
    sheet, picture = pictures[MAKES[0]]
    picture_w, picture_h = sheet.size
    pictures_dir.mkdir(parents=True, exist_ok=True)
    for make, (sheet, _) in pictures.items():
        sheet.save(pictures_dir / picture_file(make), optimize=True)
    Image.frombytes("RGBA", (w, h), atlas).save(atlas_png, optimize=True)
    keyboard = draw_keyboard()

    lines = [
        "/* Generated by tools/render_prompt_glyphs.py; do not edit.",
        " *",
        " * The layout of the port's OWN prompt-glyph atlas, the UI resource",
        " * prompt_atlas.png: shared port-assets SVGs rasterised at build time.",
        " * No game font contributed a pixel to it. Design units are font pixels (18px source cell, 19px pad",
        " * draw box); the runtime scales",
        " * them by the text scale the drawer itself uses. */",
        "#ifndef X2_PROMPT_GLYPH_ATLAS_H",
        "#define X2_PROMPT_GLYPH_ATLAS_H",
        "",
        "#include <stdint.h>",
        "",
        f"#define X2_PROMPT_ATLAS_W {w}u",
        f"#define X2_PROMPT_ATLAS_H {h}u",
        "#define X2_PROMPT_SOURCE_CELL_DESIGN 18 /* font pixels */",
        "#define X2_PROMPT_PAD_DRAW_DESIGN 19 /* font pixels */",
        "",
        "struct x2_prompt_cell {",
        "    int16_t design_w, design_h;",
        "    int16_t advance;        /* design pixels; negative rewinds */",
        "    uint8_t published;      /* 0: a retail font owns this byte */",
        "};",
        "",
        "/* A picture's place in the atlas; V counts from the bottom, like the",
        "   game's. */",
        "struct x2_button_picture { float u0, v0, u1, v1; };",
        "",
        "/* A whole key: the one character its key types, or the DirectInput code",
        "   of a key that types nothing. */",
        "struct x2_key_picture {",
        "    char name;",
        "    uint8_t key;",
        "    struct x2_button_picture picture;",
        "};",
        f"#define X2_BUTTON_ARTS {len(ARTS)}u",
        f"#define X2_BUTTON_MAKES {len(MAKES)}u",
        f"#define X2_BUTTON_ICONS {len(PAD_ICONS)}u",
        f"#define X2_KEY_PICTURES {len(KEY_PICTURES)}u",
        "",
        "/* Keyboard-key art drawn whole over a composed keycap's span: its",
        "   sheet, UVs, and design width at the 18px source height. A label's",
        "   cell keeps the cap's full height so its letters sit on the cap's",
        "   baseline. */",
        "enum { X2_KEYCAP_SHEET_ATLAS, X2_KEYCAP_SHEET_LABELS, "
        "X2_PICTURE_SHEET };",
        "struct x2_keycap_art {",
        "    float u0, v0, u1, v1;   /* bottom-origin V */",
        "    float design_w;",
        "    uint8_t sheet;",
        "};",
        "enum { X2_KEYCAP_FRAME_LEFT, X2_KEYCAP_FRAME_MIDDLE, "
        "X2_KEYCAP_FRAME_RIGHT, X2_KEYCAP_FRAME_COUNT };",
        "",
        "/* The shared keyboard set's label, in units of its cap box, and the",
        "   raster scale: a cap is X2_PROMPT_SUPERSAMPLE pixels per design",
        "   pixel. From port-assets tools/draw_keyboard.py. */",
        f"#define X2_PROMPT_SUPERSAMPLE {SS}",
        f"#define X2_KEYCAP_CAP_UNITS {keyboard.CAP_UNITS}",
        f"#define X2_KEYCAP_LABEL_SIZE {keyboard.LABEL_SIZE}",
        f"#define X2_KEYCAP_LABEL_BASELINE {keyboard.LABEL_BASELINE}",
        f"#define X2_KEYCAP_LABEL_MARGIN {keyboard.LABEL_MARGIN}",
        "/* RGB, of each art's letters */",
        "#define X2_KEYCAP_INKS { "
        + ", ".join("0x%su" % (KENNEY_GROUND if art == KENNEY else keyboard.INK)
                    .lstrip("#") for art in ARTS) + " }",
        "",
        "/* Each make's controller picture has a sheet of its own, all of one",
        "   size, and the mip levels their layout allows. Piece 0 is the",
        "   picture; piece 1 + n is the layer that shows the button of glyph n,",
        "   in the codes' order, lit on it. */",
        "#define X2_PICTURE_SHEETS { "
        + ", ".join(f'"{picture_file(make)}"' for make in MAKES) + " }",
        f"#define X2_PICTURE_SHEET_W {picture_w}u",
        f"#define X2_PICTURE_SHEET_H {picture_h}u",
        f"#define X2_PICTURE_SHEET_LEVELS {PICTURE_LEVELS}u",
        f"#define X2_PICTURE_ASPECT "
        f"{picture[0]['h'] / picture[0]['w']:.6f}f /* height / width */",
        f"#define X2_PICTURE_PIECES {len(picture)}u",
        "struct x2_picture_piece {",
        "    uint8_t code;           /* the glyph whose button it lights */",
        "    float u0, v0, u1, v1;   /* bottom-origin V */",
        "    /* where it lies on the picture, shares from its top left */",
        "    float left, top, right, bottom;",
        "};",
        "",
        f"#define X2_PROMPT_CELL_COUNT {len(entries)}u",
        "#ifdef X2_PROMPT_GLYPH_ATLAS_DEFINE",
        "extern const struct x2_prompt_cell x2_prompt_cells"
        "[X2_PROMPT_CELL_COUNT] = {",
    ]
    for e in entries:
        if not e.get("published", True):
            lines.append("    { 0, 0, 0, 0 }, /* %s 0x%02x */"
                         % (e["name"], e["code"]))
            continue
        lines.append(
            "    { %d, %d, %d, 1 }, /* %s 0x%02x */"
            % (e["design_w"], e["design_h"], e["advance"], e["name"],
               e["code"]))
    lines.append("};")

    def uv(e: dict) -> str:
        return "%.6ff, %.6ff, %.6ff, %.6ff" % (
            e["x"] / w, 1.0 - (e["y"] + e["h"]) / h,
            (e["x"] + e["w"]) / w, 1.0 - e["y"] / h)

    lines.append("extern const struct x2_button_picture x2_button_pictures"
                 "[X2_BUTTON_ARTS][X2_BUTTON_MAKES][X2_BUTTON_ICONS] = {")
    count = len(PAD_ICONS)
    for i in range(0, len(extras["looks"]), count):
        if i % (count * len(MAKES)) == 0:
            lines.append("  {")
        lines.append("    {")
        lines.extend("      { %s }, /* %s */" % (uv(e), e["name"])
                     for e in extras["looks"][i:i + count])
        lines.append("    },")
        if (i // count + 1) % len(MAKES) == 0:
            lines.append("  },")
    lines.append("};")
    lines.append("extern const struct x2_key_picture "
                 "x2_key_pictures[X2_KEY_PICTURES] = {")
    for e, (glyph, name, key) in zip(extras["keys"], KEY_PICTURES, strict=True):
        lines.append("    { %d, %d, { %s } }, /* %s */"
                     % (ord(name) if name else 0, key, uv(e), glyph))
    lines.append("};")
    lines.append("extern const struct x2_keycap_art "
                 "x2_keycap_frames[X2_BUTTON_ARTS][X2_KEYCAP_FRAME_COUNT] = {")
    for i, e in enumerate(extras["frames"]):
        u0, u1 = frame_u(e, w)
        lines.append("    %s{ %.6ff, %.6ff, %.6ff, %.6ff, %.4ff, "
                     "X2_KEYCAP_SHEET_ATLAS }%s, /* %s */"
                     % ("{ " if i % len(KEYCAP_FRAME) == 0 else "",
                        u0, 1.0 - (e["y"] + e["h"]) / h, u1, 1.0 - e["y"] / h,
                        e["design_w"],
                        " }" if (i + 1) % len(KEYCAP_FRAME) == 0 else "",
                        e["name"]))
    lines.append("};")
    lines.append("extern const struct x2_picture_piece "
                 "x2_picture_pieces[X2_BUTTON_MAKES][X2_PICTURE_PIECES] = {")
    codes = [ICON_CODEPOINTS[-1], *ICON_CODEPOINTS]
    for at, e in enumerate(piece for _, pieces in pictures.values()
                           for piece in pieces):
        code = codes[at % len(picture)]
        if at % len(picture) == 0:
            lines.append("  {")
        lines.append(
            "    { 0x%02x, %.6ff, %.6ff, %.6ff, %.6ff, %.6ff, %.6ff, %.6ff, "
            "%.6ff }, /* %s */"
            % (code, e["x"] / picture_w,
               1.0 - (e["y"] + e["h"]) / picture_h,
               (e["x"] + e["w"]) / picture_w, 1.0 - e["y"] / picture_h,
               *e["at"], e["name"]))
        if (at + 1) % len(picture) == 0:
            lines.append("  },")
    lines.append("};")
    lines.extend([
        "#else",
        "extern const struct x2_prompt_cell "
        "x2_prompt_cells[X2_PROMPT_CELL_COUNT];",
        "extern const struct x2_button_picture x2_button_pictures"
        "[X2_BUTTON_ARTS][X2_BUTTON_MAKES][X2_BUTTON_ICONS];",
        "extern const struct x2_key_picture x2_key_pictures[X2_KEY_PICTURES];",
        "extern const struct x2_keycap_art "
        "x2_keycap_frames[X2_BUTTON_ARTS][X2_KEYCAP_FRAME_COUNT];",
        "extern const struct x2_picture_piece "
        "x2_picture_pieces[X2_BUTTON_MAKES][X2_PICTURE_PIECES];",
        "#endif",
        "",
        "#endif /* X2_PROMPT_GLYPH_ATLAS_H */",
        "",
    ])
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("\n".join(lines), encoding="ascii")
    print(f"generated {out}: {len(entries)} cells on {w}x{h}, "
          f"{atlas_png.stat().st_size} bytes")
    return w, h, len(entries)


def check_picture(make: str, sheet: Image.Image, pieces: list[dict]) -> None:
    if any(edge % PICTURE_TEXEL for piece in pieces
           for edge in (*sheet.size, piece["x"], piece["y"], piece["w"],
                        piece["h"])):
        raise SystemExit(f"pad glyph atlas selftest: a piece of {make}'s "
                         "sheet shares a texel of the coarsest level")
    for piece in pieces[1:]:
        if piece["w"] * piece["h"] > pieces[0]["w"] * pieces[0]["h"] // 8:
            raise SystemExit(f"pad glyph atlas selftest: {piece['name']} lights "
                             "more of the picture than a button")


def selftest(compiler: str | None) -> int:
    """Exercise rasterisation and the generated header's two-TU C contract."""
    frames = keycap_frames()
    if any(set(frame) != set(KEYCAP_FRAME) for frame in frames.values()):
        raise SystemExit("pad glyph atlas selftest: keycap slicing broken")
    w, h, atlas, entries, extras = build()
    if not any(atlas[i * 4 + 3] for i in range(len(atlas) // 4)):
        raise SystemExit("pad glyph atlas selftest: atlas has no ink")
    for make, (sheet, pieces) in build_pictures().items():
        check_picture(make, sheet, pieces)
    by_name = {e["name"]: e for e in entries}
    for at, art in enumerate(ARTS):
        slices = extras["frames"][at * len(KEYCAP_FRAME):][:len(KEYCAP_FRAME)]
        if [e["name"] for e in slices] != \
                [f"{art} {name}" for name in KEYCAP_FRAME]:
            raise SystemExit("pad glyph atlas selftest: a keycap frame is not "
                             "its three slices, in order")
        body = stretched_alpha(atlas, w, slices[1], 64)
        if min(body) != max(body):
            raise SystemExit("pad glyph atlas selftest: the stretched keycap "
                             f"middle fades at its ends (alpha {body[0]}.."
                             f"{max(body)}); it samples past its own texels")
    # Kenney's marks are holes: one left open is lost on a like background.
    for e in extras["keys"] + extras["looks"][:len(MAKES) * len(PAD_ICONS)]:
        def alpha(x: int, y: int, e: dict = e) -> int:
            return atlas[((e["y"] + y) * w + e["x"] + x) * 4 + 3]
        for y in range(e["h"]):
            run = [x for x in range(e["w"]) if alpha(x, y) > 127]
            if e in extras["keys"] and run and run[-1] - run[0] + 1 != len(run):
                raise SystemExit(f"pad glyph atlas selftest: {e['name']} has a "
                                 "hole its ground does not fill")
    face_a = by_name["face_a"]
    if face_a["advance"] != PAD_ADVANCE:
        raise SystemExit("pad glyph atlas selftest: pad advance changed")
    if (face_a["design_w"], face_a["design_h"]) != \
            (PAD_DRAW_SIZE, PAD_DRAW_SIZE):
        raise SystemExit("pad glyph atlas selftest: pad art no longer fills "
                         "its reserved advance footprint")
    # The cell follows the rows the cap covers: a cap filling every row needs
    # only the body's own height, and the shipped cap, inset, needs more.
    full = bytes([255]) * (CAP_MIDDLE_UNITS * 4 * SOURCE_CELL * SS)
    if keycap_cell_height(full) != round(SOURCE_CELL * KEYCAP_BODY_OVER_CAPS):
        raise SystemExit("pad glyph atlas selftest: a full-height cap was not "
                         "sized to the body alone")
    if by_name["keycap_left"]["design_h"] <= keycap_cell_height(full):
        raise SystemExit("pad glyph atlas selftest: the shipped cap's inset "
                         "rows did not enlarge its cell")

    raw = ROOT / "scratch" / "raw"
    raw.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="prompt-atlas-selftest-", dir=raw) as tmp:
        work = Path(tmp)
        blank_middle = work / "blank-middle.svg"
        blank_middle.write_text(
            '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 180 72" '
            'width="180" height="72">'
            '<rect x="0" y="0" width="16" height="72" fill="#fff"/>'
            '<rect x="164" y="0" width="16" height="72" fill="#fff"/>'
            "</svg>\n",
            encoding="ascii",
        )
        try:
            rasterise_keycap_frame(blank_middle)
        except SystemExit as error:
            if "'middle' slice rasterised fully transparent" not in str(error):
                raise
        else:
            raise SystemExit(
                "pad glyph atlas selftest: transparent keycap slice was accepted"
            )
        header = work / "prompt_glyph_atlas.h"
        generated_w, generated_h, generated_count = emit_header(
            header, work / "prompt_atlas.png", work)
        cells = with_gaps(entries)
        if (generated_w, generated_h, generated_count) != (w, h, len(cells)):
            raise SystemExit("pad glyph atlas selftest: emitted summary changed")
        gaps = [c["code"] for c in cells if not c.get("published", True)]
        if gaps != [code for code in RETAIL_FONT_CODEPOINTS
                    if cells[0]["code"] <= code <= cells[-1]["code"]] \
                or len(cells) != len(entries) + len(gaps):
            raise SystemExit("pad glyph atlas selftest: retail-font bytes are "
                             "not exactly the unpublished cells")
        (work / "define.cpp").write_text(
            "#define X2_PROMPT_GLYPH_ATLAS_DEFINE\n"
            '#include "prompt_glyph_atlas.h"\n',
            encoding="ascii",
        )
        (work / "extern.cpp").write_text(
            '#include "prompt_glyph_atlas.h"\n'
            "int main() {\n"
            "    return x2_prompt_cells[0].design_w == "
            "X2_PROMPT_PAD_DRAW_DESIGN && x2_key_pictures[0].name == '0' "
            "? 0 : 1;\n"
            "}\n",
            encoding="ascii",
        )
        compiler_argv = shlex.split(compiler or os.environ.get("CXX", "c++"))
        if not compiler_argv:
            raise SystemExit("pad glyph atlas selftest: empty C++ compiler command")
        result = subprocess.run(
            [*compiler_argv, "-std=c++20", "-I", str(work),
             str(work / "define.cpp"), str(work / "extern.cpp"),
             "-o", str(work / "header-contract")],
            text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
            check=False,
        )
        if result.returncode:
            raise SystemExit(
                "pad glyph atlas selftest: define/extern header compile failed:\n"
                + result.stdout
            )
        run = subprocess.run(
            [str(work / "header-contract")], text=True,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False,
        )
        if run.returncode:
            raise SystemExit(
                "pad glyph atlas selftest: define/extern linked check failed:\n"
                + run.stdout
            )
    print("pad glyph atlas selftest: %d codepoints on a %dx%d atlas, "
          "all slices inked, metrics and define/extern contract intact"
          % (len(entries), w, h))
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--selftest", action="store_true")
    parser.add_argument("--print-inputs", action="store_true")
    parser.add_argument("--cxx", help="C++ compiler command for --selftest")
    parser.add_argument("out", nargs="*", type=Path,
                        metavar="HEADER ATLAS PICTURE")
    args = parser.parse_args()

    choices = int(args.selftest) + int(args.print_inputs) + int(len(args.out) == 3)
    if choices != 1:
        parser.error("choose one output header, atlas and picture, --selftest, or --print-inputs")
    if args.cxx and not args.selftest:
        parser.error("--cxx is only valid with --selftest")
    if args.print_inputs:
        for path in shared_source_paths():
            print(path.resolve())
        return 0
    if args.selftest:
        return selftest(args.cxx)
    emit_header(*args.out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
