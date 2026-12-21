#!/usr/bin/env bash
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"

OBJ="$ROOT/build/host/obj"
TESTS="$ROOT/build/host/tests"
CXX=${CXX:-g++}
CXXFLAGS=(-std=c++17 -O2 -g -Wall -Wextra -I"$ROOT" -I"$ROOT/third_party")

mkdir -p "$TESTS"

compile() {
    local output=$1
    shift
    "$CXX" "${CXXFLAGS[@]}" "$@" -o "$output"
}

compile "$TESTS/test_core" tests/test_core.cpp \
    "$OBJ/core/settings.o" "$OBJ/core/theme.o" "$OBJ/core/i18n.o" \
    "$OBJ/core/text_layout.o" "$OBJ/core/stb_impl.o" "$OBJ/core/image_pipeline.o" \
    "$OBJ/core/text_file.o" "$OBJ/platform/paths.o" "$OBJ/platform/log.o" \
    -lm -lpthread

compile "$TESTS/test_protocols" tests/test_protocols.cpp "$OBJ/printers/protocols.o"

compile "$TESTS/test_print_job" tests/test_print_job.cpp \
    "$OBJ/printers/print_job.o" "$OBJ/printers/protocols.o" \
    "$OBJ/transport/fake_transport.o" "$OBJ/platform/log.o" -lpthread

"$TESTS/test_core"
"$TESTS/test_protocols"
"$TESTS/test_print_job"

python3 - <<'PY'
import json
import re
import shlex
import struct
import sys
from pathlib import Path

root = Path.cwd()
errors = []

def fail(message):
    errors.append(message)

desktop = root / "applaunch/applications/thermoprint.desktop"
if not desktop.is_file():
    fail("missing desktop entry")
else:
    values = {}
    section = None
    for raw in desktop.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or line.startswith(";"):
            continue
        if line.startswith("[") and line.endswith("]"):
            section = line
            continue
        if "=" in line and section == "[Desktop Entry]":
            key, value = line.split("=", 1)
            values[key.strip()] = value.strip()
    if section != "[Desktop Entry]" and "[Desktop Entry]" not in desktop.read_text(encoding="utf-8"):
        fail("desktop entry has no [Desktop Entry] section")
    for key, expected in {
        "Name": "ThermoPrint",
        "Exec": "bin/run-thermoprint",
        "Terminal": "false",
        "Icon": "share/images/thermoprint.png",
        "Type": "Application",
    }.items():
        if values.get(key) != expected:
            fail(f"desktop {key}={values.get(key)!r}, expected {expected!r}")

icon = root / "applaunch/share/images/thermoprint.png"
if not icon.is_file():
    fail("missing app icon")
else:
    data = icon.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        fail("app icon is not a PNG")
    else:
        width, height = struct.unpack(">II", data[16:24])
        if (width, height) != (256, 256):
            fail(f"app icon is {width}x{height}, expected 256x256")

wrapper = root / "applaunch/bin/run-thermoprint"
if not wrapper.is_file():
    fail("missing wrapper script")
else:
    if not (wrapper.stat().st_mode & 0o111):
        fail("wrapper is not executable")
    text = wrapper.read_text(encoding="utf-8")
    if "THERMOPRINT_ASSETS" not in text or "exec" not in text or "thermoprint" not in text:
        fail("wrapper does not configure assets and exec thermoprint")

version = (root / "VERSION").read_text(encoding="utf-8").strip()
if not re.fullmatch(r"\d+\.\d+\.\d+", version):
    fail(f"VERSION is not a MAJOR.MINOR.PATCH version: {version!r}")
metadata = root / "app-builder.json"
if metadata.is_file():
    try:
        built_version = json.loads(metadata.read_text(encoding="utf-8")).get("version")
        if built_version != version:
            fail(f"app-builder.json version {built_version!r} != VERSION {version!r}")
    except json.JSONDecodeError as exc:
        fail(f"invalid app-builder.json: {exc}")

shots_dir = root / "build/preview/shots"
shots = sorted(shots_dir.glob("*.png"))
for shot in shots:
    data = shot.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        fail(f"{shot.name} is not a PNG")
        continue
    width, height = struct.unpack(">II", data[16:24])
    if (width, height) != (320, 170):
        fail(f"{shot.name} is {width}x{height}, expected 320x170")

if shots:
    print(f"packaging_and_shots: desktop, icon, wrapper ok; {len(shots)} screenshot(s) 320x170")

if errors:
    for message in errors:
        print(f"FAIL {message}", file=sys.stderr)
    sys.exit(1)
print("packaging: desktop, icon, wrapper ok")
PY

BIN="$ROOT/build/host/bin/thermoprint"
if [ -x "$BIN" ] && [ "${1:-}" != "--no-cli" ]; then
    "$BIN" --help > "$TESTS/help.txt"
    grep -q "Usage:" "$TESTS/help.txt"
    "$BIN" --version > "$TESTS/version.txt"
    grep -q "thermoprint $(tr -d '[:space:]' < VERSION)" "$TESTS/version.txt"
    if "$BIN" --bogus > /dev/null 2>&1; then
        echo "FAIL bogus CLI option should fail" >&2
        exit 1
    fi
    echo "cli: help, version ok"
fi

echo "all tests passed"
