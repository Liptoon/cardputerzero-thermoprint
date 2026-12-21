#!/usr/bin/env bash
# Downloads the LVGL source tree used by the build into third_party/lvgl.
# The directory is ignored by git; run this once after cloning, or let make do it.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
lvgl_dir="${LVGL_DIR:-$root/third_party/lvgl}"
ref="${LVGL_REF:-v9.5.0}"

case "$lvgl_dir" in
    /*) ;;
    *) lvgl_dir="$root/$lvgl_dir" ;;
esac

if [ -f "$lvgl_dir/CMakeLists.txt" ]; then
    echo "LVGL already present in $lvgl_dir"
    exit 0
fi

url="https://github.com/lvgl/lvgl/archive/refs/tags/${ref}.tar.gz"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

echo "Fetching LVGL $ref from $url"
if command -v curl >/dev/null 2>&1; then
    curl -fsSL "$url" -o "$tmp/lvgl.tar.gz"
elif command -v wget >/dev/null 2>&1; then
    wget -qO "$tmp/lvgl.tar.gz" "$url"
else
    echo "error: curl or wget is required" >&2
    exit 1
fi

mkdir -p "$lvgl_dir"
tar -xzf "$tmp/lvgl.tar.gz" --strip-components=1 -C "$lvgl_dir"
echo "LVGL $ref unpacked into $lvgl_dir"
