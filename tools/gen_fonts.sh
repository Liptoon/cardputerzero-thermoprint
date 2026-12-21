#!/usr/bin/env bash
# Generates static LVGL UI fonts from the bundled Inter TTFs.
set -euo pipefail

cd "$(dirname "$0")/.."
CONV="tools/node_modules/.bin/lv_font_conv"
if [ ! -x "$CONV" ]; then
    echo "missing $CONV; run: npm install --prefix tools lv_font_conv@1.5.3" >&2
    exit 1
fi

mkdir -p ui/fonts
RANGES=(-r 0x20-0x7E -r 0xA0-0x17F -r 0x2013-0x2014 -r 0x2018-0x201D -r 0x2022 -r 0x2026 -r 0x20AC -r 0x2190-0x2193)

gen() {
    local weight="$1" size="$2"
    "$CONV" --font "assets/fonts/Inter-${weight}.ttf" "${RANGES[@]}" \
        --size "$size" --bpp 4 --format lvgl --lv-include lvgl.h \
        --lv-font-name "lv_font_inter_${size}" \
        -o "ui/fonts/lv_font_inter_${size}.c"
}

gen Regular 11
gen Medium 12
gen SemiBold 14
gen SemiBold 18
gen Bold 24

echo "generated UI fonts in ui/fonts"
