#!/usr/bin/env python3
"""Generates sample text, images and the APPLaunch icon.

Run from project root:
    PYTHONPATH=tools/pylib python3 tools/gen_samples.py
"""

from pathlib import Path
import io
import sys

try:
    import cairosvg
    from PIL import Image, ImageDraw, ImageFont
except ImportError as exc:
    sys.exit("missing dependencies; run: pip3 install --target tools/pylib cairosvg pillow")

ROOT = Path(__file__).resolve().parent.parent
SAMPLES = ROOT / "assets" / "samples"
ICON_OUT = ROOT / "applaunch" / "share" / "images"
SVG_DIR = ROOT / "assets" / "icons" / "svg"

BG = (20, 20, 19)
CARD = (31, 30, 27)
ACCENT = (229, 107, 63)
PAPER = (243, 238, 227)


def load_font(name: str, size: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(str(ROOT / "assets" / "fonts" / name), size)


def make_sample_poster() -> None:
    width, height = 640, 400
    image = Image.new("RGB", (width, height), (246, 244, 240))
    draw = ImageDraw.Draw(image)

    draw.rounded_rectangle((24, 24, width - 24, height - 24), radius=28, outline=(28, 28, 28), width=6)
    draw.rounded_rectangle((52, 52, 210, 210), radius=24, fill=(28, 28, 28))
    glyph_svg = (SVG_DIR / "printer.svg").read_text(encoding="utf-8").replace("currentColor", "#f6f4f0")
    png = cairosvg.svg2png(bytestring=glyph_svg.encode("utf-8"), output_width=280, output_height=280)
    glyph = Image.open(io.BytesIO(png)).convert("RGBA")
    glyph = glyph.resize((112, 112), Image.LANCZOS)
    image.paste(glyph, (75, 75), glyph)

    draw.text((240, 58), "ThermoPrint", font=load_font("Inter-Bold.ttf", 58), fill=(24, 24, 24))
    draw.text((242, 130), "etykiety i paragony", font=load_font("Inter-Medium.ttf", 30), fill=(70, 70, 70))

    draw.rounded_rectangle((242, 186, 574, 234), radius=24, fill=(28, 28, 28))
    draw.text((262, 195), "Fichero D11S  /  Cat", font=load_font("Inter-SemiBold.ttf", 24), fill=(246, 244, 240))

    for i in range(32):
        shade = int(24 + i * 200 / 31)
        draw.rectangle((56 + i * 16, 266, 56 + i * 16 + 15, 294), fill=(shade, shade, shade))
    draw.text((56, 304), "ĄĆĘŁŃÓŚŹŻ ąćęłńóśźż", font=load_font("DejaVuSans-Bold.ttf", 30), fill=(24, 24, 24))
    draw.text((56, 345), "gradient 0-100%  /  test ditheringu", font=load_font("DejaVuSans.ttf", 17), fill=(70, 70, 70))

    image.save(SAMPLES / "thermoprint.png")


def make_gradient() -> None:
    width, height = 640, 400
    image = Image.new("RGB", (width, height), (255, 255, 255))
    pixels = image.load()
    for x in range(width):
        for y in range(height):
            value = int(255 * x / (width - 1))
            pixels[x, y] = (value, value, value)
    draw = ImageDraw.Draw(image)
    for i, value in enumerate((40, 90, 140, 190, 240)):
        draw.ellipse((40 + i * 115, 250, 140 + i * 115, 350), fill=(value, value, value), outline=(20, 20, 20), width=2)
    draw.rectangle((0, 0, width - 1, height - 1), outline=(20, 20, 20), width=4)
    image.save(SAMPLES / "gradient.png")


def make_hello_text() -> None:
    text = (
        "ThermoPrint\n"
        "Drukarka termiczna\n"
        "\n"
        "Ząbki, żółć, gęślą jaźń.\n"
        "ĄĆĘŁŃÓŚŹŻ\n"
        "ąćęłńóśźż\n"
        "\n"
        "To jest test polskich znaków\n"
        "na etykiecie 30 x 14 mm.\n"
    )
    (SAMPLES / "hello.txt").write_text(text, encoding="utf-8")


def make_app_icon() -> None:
    size = 256
    scale = 4
    big = size * scale
    image = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((0, 0, big - 1, big - 1), radius=56 * scale, fill=BG + (255,))
    draw.rounded_rectangle((8 * scale, 8 * scale, big - 8 * scale - 1, big - 8 * scale - 1), radius=50 * scale,
                           outline=CARD + (255,), width=2 * scale)
    draw.rounded_rectangle((38 * scale, 38 * scale, big - 38 * scale - 1, big - 38 * scale - 1), radius=36 * scale,
                           fill=ACCENT + (255,))
    glyph_svg = (SVG_DIR / "printer.svg").read_text(encoding="utf-8").replace("currentColor", "#f3eee3")
    png = cairosvg.svg2png(bytestring=glyph_svg.encode("utf-8"), output_width=560, output_height=560)
    glyph = Image.open(io.BytesIO(png)).convert("RGBA").resize((148 * scale, 148 * scale), Image.LANCZOS)
    image.alpha_composite(glyph, (54 * scale, 54 * scale))
    draw = ImageDraw.Draw(image)
    draw.rounded_rectangle((78 * scale, 196 * scale, big - 78 * scale - 1, 210 * scale), radius=7 * scale,
                           fill=PAPER + (255,))
    image = image.resize((size, size), Image.LANCZOS)
    ICON_OUT.mkdir(parents=True, exist_ok=True)
    image.save(ICON_OUT / "thermoprint.png")


def main() -> None:
    SAMPLES.mkdir(parents=True, exist_ok=True)
    make_sample_poster()
    make_gradient()
    make_hello_text()
    make_app_icon()
    print(f"generated samples in {SAMPLES}")


if __name__ == "__main__":
    main()
