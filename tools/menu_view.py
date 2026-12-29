#!/usr/bin/env python3
"""Draw one of the game's menus from its files, without the game (plan 0281).

    uv run python tools/menu_view.py team OUT.png --mode 0 --text name=Magneto

The menu's layout (UI/menus/<menu>.XMLB) names its items and its scene, whose
transforms place them; menu_view/menu_scene.c draws their models and this adds
the words. What the game itself writes comes from menu_view/<menu>.json, or
from --text. The look of a change is checked in the game once at the end: the
background, the heroes and the game's own placement in code are not here.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from desktop_shortcut import configured_install  # noqa: E402
from shared_dir import shared_dir  # noqa: E402
import xmlb  # noqa: E402

SPACE = (512.0, 384.0)
FONT = ROOT / "assets" / "fonts" / "Barlow-BlackItalic.ttf"
# A capital's height at scale 1, in the menus' units.
CAPITAL = 6.6
SMALL = 0.8
COLOURS = {"STYLE_VALUE_MED": (20, 140, 220)}
TEXT = (235, 235, 235)


def refuse(message: str) -> None:
    raise SystemExit(f"menu_view: {message}")


def find(folder: Path, name: str) -> Path | None:
    """A file of the install, whose names mix upper and lower case."""
    at = folder
    for part in name.split("/"):
        at = next((entry for entry in at.iterdir()
                   if entry.name.lower() == part.lower()), None) \
            if at and at.is_dir() else None
    return at


def drawer() -> Path:
    """menu_scene, built when its source is newer."""
    alchemy = Path(shared_dir("alchemy", "tools/xmlb.py"))
    source = ROOT / "tools" / "menu_view" / "menu_scene.c"
    program = ROOT / "build" / "menu_view" / "menu_scene"
    if not program.is_file() or \
            program.stat().st_mtime < source.stat().st_mtime:
        program.parent.mkdir(parents=True, exist_ok=True)
        readers = sorted(str(path) for path in (alchemy / "src").glob("igb*.c"))
        subprocess.run(["cc", "-O2", f"-I{alchemy}/src", f"-I{alchemy}/include",
                        str(source), *readers, "-lm", "-o", str(program)],
                       check=True)
    return program


def opened(layout, values: dict, mode: int) -> float:
    """Where in the scene's animation the menu's parts have slid in: the
    sample's word for this mode, else the end of the layout's own opening."""
    ends = {node.get("type"): float(node.get("end", 0)) for node in layout.children
            if node.name.lower() == "anim"}
    return values.get("opened", {}).get(str(mode), ends.get("open", 1.0))


def items_of(layout, mode: int) -> list[dict[str, str]]:
    items = [dict(node.attrs) for node in layout.children
             if node.name.lower() == "item"]
    return [item for item in items
            if "mode" not in item or str(mode) in item["mode"].split()]


class Words:
    """Text as the port's font draws it: small letters are small capitals."""

    def __init__(self, picture: Image.Image) -> None:
        self.draw = ImageDraw.Draw(picture)
        self.unit = picture.height / SPACE[1]
        self.left = (picture.width - SPACE[0] * self.unit) / 2.0

    def font(self, height: float) -> ImageFont.FreeTypeFont:
        size = height * self.unit / 0.7  # Barlow's capitals are 0.7 em
        return ImageFont.truetype(str(FONT), max(4, round(size)))

    def pixel(self, x: float, z: float) -> tuple[float, float]:
        return self.left + x * self.unit, (SPACE[1] - z) * self.unit

    def write(self, x: float, z: float, text: str, align: str,
              scale: float = 1.0, colour: tuple[int, int, int] = TEXT) -> None:
        big = self.font(CAPITAL * scale)
        small = self.font(CAPITAL * scale * SMALL)
        runs = [(letter.upper(), small if letter.islower() else big)
                for letter in text]
        width = sum(font.getlength(letter) for letter, font in runs)
        across, down = self.pixel(x, z)
        across -= {"LEFT": 0.0, "RIGHT": width}.get(align, width / 2.0)
        base = down + CAPITAL * scale * self.unit / 2.0
        for letter, font in runs:
            self.draw.text((across, base), letter, font=font, anchor="ls",
                           fill=colour, stroke_width=1, stroke_fill=(0, 0, 0))
            across += font.getlength(letter)

    def bar(self, x: float, z: float, width: float, height: float,
            colour: tuple[int, int, int]) -> None:
        left, top = self.pixel(x, z + height / 2.0)
        self.draw.rectangle((left, top, left + width * self.unit,
                             top + height * self.unit), fill=colour)


def hero_card(words: Words, x: float, z: float, hero: dict) -> None:
    """A hero's card, which the game writes itself: offsets from its item, as
    src/native/hero_card_text.hpp leaves them."""
    words.write(x - 62, z + 20, hero["name"], "LEFT")
    words.write(x + 58, z + 20, str(hero["level"]), "RIGHT")
    words.write(x + 58, z + 4.5, "HEALTH", "RIGHT", 0.85)
    words.write(x + 58, z - 17, "ENERGY", "RIGHT", 0.85)
    words.bar(x - 49, z - 3, 105 * hero["health"], 8, (255, 64, 0))
    words.bar(x - 31, z - 24, 87 * hero["energy"], 8, (40, 130, 190))


def draw_menu(game: Path, menu: str, mode: int, size: tuple[int, int],
              values: dict) -> Image.Image:
    layout_path = find(game, f"UI/menus/{menu}.xmlb") or \
        refuse(f"the game has no menu {menu}")
    layout = xmlb.parse(layout_path.read_bytes())
    scene = find(game, "UI/menus/%s.igb" % layout.get("igb", menu)) or \
        refuse(f"{menu} has no scene")
    items = items_of(layout, mode)
    lines = []
    for item in items:
        model = item.get("model")
        path = find(game, model + ".igb") if model else None
        if path:
            lines.append(f"{item['name']}\t{path}")
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / "picture.rgb"
        found = subprocess.run(
            [str(drawer()), str(scene), str(size[0]), str(size[1]),
             str(opened(layout, values, mode)), str(out)],
            input="\n".join(lines) + "\n", capture_output=True, text=True,
            check=False)
        if found.returncode:
            refuse(found.stderr.strip() or f"menu_scene ended with {found.returncode}")
        picture = Image.frombytes("RGB", size, out.read_bytes())
    places = {}
    for line in found.stdout.splitlines():
        name, x, _, z, box = line.split("\t")
        places[name] = (float(x), float(z), float(box))
    write_items(Words(picture), items, places, values)
    return picture


def write_items(words: Words, items: list[dict[str, str]],
                places: dict[str, tuple[float, float, float]], values: dict) -> None:
    heroes = iter(values.get("heroes", []))
    text = values.get("text", {})
    for item in items:
        name = item.get("name", "")
        if name not in places:
            continue
        x, z, box = places[name]
        if item.get("type") == "MENU_ITEM_CHAR_SUMMARY":
            hero = next(heroes, None)
            if hero:
                hero_card(words, x, z, hero)
            continue
        said = text.get(name)
        if said is None and "text" in item:
            key = item["text"].rsplit("@", 1)[-1]
            said = text.get(key, key.partition("_")[2].capitalize())
        if said:
            align = item.get("textalignx", "CENTER").rsplit("_", 1)[-1]
            prompt = values.get("prompt_scale", 1.0) \
                if name.startswith("desctext") else 1.0
            x += {"LEFT": -box, "RIGHT": box}.get(align, 0.0) / 2.0
            words.write(x, z, said, align, prompt,
                        COLOURS.get(item.get("style", ""), TEXT))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("menu")
    parser.add_argument("out", type=Path)
    parser.add_argument("--mode", type=int, default=0,
                        help="the menu's screen, as its layout numbers them")
    parser.add_argument("--size", default="1600x900")
    parser.add_argument("--game", type=Path, help="the installed game")
    parser.add_argument("--text", action="append", default=[],
                        metavar="ITEM=WORDS")
    options = parser.parse_args()
    sample = ROOT / "tools" / "menu_view" / f"{options.menu}.json"
    values = json.loads(sample.read_text()) if sample.is_file() else {}
    for pair in options.text:
        name, _, said = pair.partition("=")
        values.setdefault("text", {})[name] = said
    width, _, height = options.size.partition("x")
    picture = draw_menu(options.game or configured_install(), options.menu,
                        options.mode, (int(width), int(height)), values)
    picture.save(options.out)
    print(options.out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
