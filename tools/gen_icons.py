#!/usr/bin/env python3
"""Generates white alpha-mask PNG icons from Lucide SVGs.

Run from project root:
    PYTHONPATH=tools/pylib python3 tools/gen_icons.py
"""

from pathlib import Path
import io
import sys
import urllib.request
import xml.etree.ElementTree as ET

try:
    import cairosvg
    from PIL import Image
except ImportError as exc:
    sys.exit("missing dependencies; run: pip3 install --target tools/pylib cairosvg pillow")

VERSION = "0.468.0"
BASE = f"https://unpkg.com/lucide-static@{VERSION}/icons"
ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "icons" / "ui"
SVG_CACHE = ROOT / "assets" / "icons" / "svg"

ICONS = {
    "text": "text-cursor-input",
    "file": "file-text",
    "image": "image",
    "printer": "printer",
    "printer-check": "printer-check",
    "settings": "settings",
    "tools": "sliders-horizontal",
    "theme": "palette",
    "language": "languages",
    "align-left": "align-left",
    "align-center": "align-center",
    "align-right": "align-right",
    "font": "case-sensitive",
    "bold": "bold",
    "size": "a-large-small",
    "copies": "copy",
    "label": "tag",
    "brightness": "sun-medium",
    "contrast": "contrast",
    "invert": "blend",
    "threshold": "circle-dot",
    "dither": "grid-3x3",
    "rotate": "rotate-cw",
    "fit": "maximize",
    "cover": "crop",
    "scan": "radar",
    "refresh": "refresh-cw",
    "back": "chevron-left",
    "next": "chevron-right",
    "check": "check",
    "close": "x",
    "signal": "wifi",
    "battery": "battery-medium",
    "eye": "eye",
    "edit": "pen-line",
    "diagnostics": "activity",
    "bluetooth": "bluetooth",
    "play": "play",
    "stop": "square",
    "alert": "circle-alert",
    "ok": "circle-check",
    "folder": "folder-open",
    "roll": "scroll-text",
    "add": "plus",
    "remove": "minus",
}


def fetch_svg(name: str) -> str:
    SVG_CACHE.mkdir(parents=True, exist_ok=True)
    target = SVG_CACHE / f"{name}.svg"
    if not target.exists():
        url = f"{BASE}/{name}.svg"
        data = urllib.request.urlopen(url, timeout=30).read().decode("utf-8")
        target.write_text(data, encoding="utf-8")
    return target.read_text(encoding="utf-8")


def render(svg: str, size: int) -> Image.Image:
    svg = svg.replace("currentColor", "#ffffff")
    render_size = size * 8
    png = cairosvg.svg2png(bytestring=svg.encode("utf-8"), output_width=render_size, output_height=render_size)
    image = Image.open(io.BytesIO(png)).convert("RGBA")
    image = image.resize((size, size), Image.LANCZOS)
    r, g, b, a = image.split()
    white = Image.new("L", image.size, 255)
    return Image.merge("RGBA", (white, white, white, a))


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for alias, name in ICONS.items():
        svg = fetch_svg(name)
        for size in (24, 32):
            image = render(svg, size)
            path = OUT / f"{alias}_{size}.png"
            image.save(path)
    print(f"generated {len(ICONS) * 2} icons in {OUT}")


if __name__ == "__main__":
    main()
