# ThermoPrint for Cardputer Zero

Native LVGL 9.5 graphical application (320 x 170 display, Linux framebuffer,
keyboard only, no touch) for printing text and images on the Fichero D11S
label printer and Cat roll printers. Launched from APPLaunch.

## Features

- Text editor with direct keyboard input and loading text files (UTF-8, CP1250
  fallback; BOM and CRLF are normalized).
- Left/center/right alignment, four DejaVu font families (Sans, Sans Condensed,
  Sans Mono, Serif) in regular and bold, three sizes, 1-9 copies.
- Fichero D11S labels 30 x 14 mm, 50 x 14 mm and custom length in mm
  (20-120 mm), longer/shorter edge orientation, media type (gap, black mark,
  continuous), pagination and page preview.
- PNG, JPG and BMP images: contain/cover fit, rotation 0/90/180/270,
  brightness, contrast, invert, threshold and dithering: Floyd-Steinberg,
  Atkinson, halftone, threshold and none. Filters apply to images only.
- Printers: automatic scanning at startup (continuous BLE discovery while
  disconnected; can be disabled in Settings), search and connection over BlueZ
  D-Bus (BLE GATT) and RFCOMM (SPP), status, test print, diagnostics and log.
  Printer demo is available under Diagnostics and can be hidden in Settings.
- Three themes switched live: Graphite paper (default), Light paper, Mono.
- Polish and English, following the system language by default, with a manual
  switch. UI font: Inter with Polish glyphs.
- Version number shown in the Settings header and in `--version`.

## Public API

The public interface of the application consists of:

- CLI: `thermoprint [--help|-h] [--version]`; exit code `0` on success, `2` for
  an unknown option.
- Environment variables described in "Configuration and environment variables".
- The `config.json` format (UTF-8) with keys: `theme`, `language`,
  `last_printer`, `browser_dir`, `autoscan`, `autoconnect`, `show_demo`,
  `text_font`, `text_bold`, `text_size`, `text_align`, `copies`,
  `label_preset`, `label_custom_mm`, `label_portrait`, `paper_type`, `density`,
  `image_fit`, `image_rotate`, `image_brightness`, `image_contrast`,
  `image_threshold`, `image_invert`, `image_dither`. Numeric values outside the
  allowed range are clamped.

## Controls

| Key | Action |
|---|---|
| Arrows (also QWERTY-WASD outside the editor) | focus navigation |
| Enter | confirm / select |
| Tab | switch Edit / Preview |
| Esc (short press) | back |
| Esc (long press, >= 700 ms) | exit the application |
| Ctrl+P | print screen |
| Ctrl+O | text or image browser |
| Ctrl+S | save text (`thermoprint.txt` to the SD card or home directory) |
| Ctrl+Space | special character palette (in the editor) |
| Backspace | delete in the editor, go back elsewhere |

In the editor characters are typed directly and Enter inserts a new line.
Cardputer Zero custom key codes (arrows, Fn, Ctrl) are defined in
`platform/keypad.cpp` and require confirmation on the device.

## Building

Host requirements: `g++`, `cmake`, `make`, `libsystemd` headers, `libbluetooth`
headers, `python3` with PIL for regenerating assets, and optionally ImageMagick
(`magick`) to convert PPM snapshots to PNG.

```bash
./tools/fetch-lvgl.sh       # downloads LVGL v9.5.0 to third_party/lvgl (once per clone)
make -j                     # host build: build/host/bin/thermoprint
make test                   # unit, protocol, fake transport and packaging tests
make preview                # 21 snapshots 320x170 -> build/preview/shots
make check                  # validate .desktop, icon and binary
make device                 # AArch64 build (needs toolchain and libraries)
make stage                  # package tree in build/stage
make deb                    # .deb package in dist/
```

`third_party/lvgl/` is not tracked by git; `make` runs `tools/fetch-lvgl.sh`
automatically if the directory is missing.

### AArch64 build and .deb package

The Cardputer Zero target runs Ubuntu 24.04 arm64 (glibc 2.39). The device build
needs an AArch64 toolchain and arm64 headers for `libsystemd` and `libbluetooth`.
Keep local paths and the device address in `local.env` (ignored by git). A
template is provided in `local.env.example`:

```bash
cp local.env.example local.env
# fill in local.env:
#   DEVICE_CROSS_COMPILE=/path/to/toolchain/bin/aarch64-buildroot-linux-gnu-
#   CROSS_SYSROOT=/path/to/sysroot
#   CARDPUTER_HOST=user@host
make device
make deb
# dist/thermoprint_0.4.1_arm64.deb
```

The `Makefile` loads `local.env` automatically, so values can also be passed on
the command line or through environment variables. `CROSS_SYSROOT` is the root
directory with arm64 headers and libraries (for dynamic linking against
`libsystemd` and `libbluetooth`). Without it the Makefile links statically
(`STATIC=1`) if the toolchain provides a static glibc.

Installation on the device over SSH (root login is required on the target; the
script checks the architecture and APPLaunch presence itself).
`tools/deploy.sh` reads `CARDPUTER_HOST` from `local.env`; `--host` still
overrides it:

```bash
tools/deploy.sh
# or without rebuilding:
tools/deploy.sh --no-build
# or for an explicit target:
tools/deploy.sh --host user@host
```

After installation the ThermoPrint entry appears in the APPLaunch carousel.
Running `tools/check-launcher.sh` on the device shows the package state, entry,
libraries, Bluetooth, framebuffer and keyboard.

The host LVGL build uses the Linux framebuffer (`platform/display.cpp`), and
snapshots are rendered by the hardware-free `tests/preview_screens.cpp` harness
(offscreen, same UI code). No SDL2 dependency is required.

### Assets

`third_party/` contains LVGL v9.5.0 (downloaded by `tools/fetch-lvgl.sh`) and
the `stb_image`, `stb_image_resize2` and `stb_truetype` header libraries.
Printing fonts (DejaVu) and Inter live in `assets/fonts/` with their licenses.
UI icons come from Lucide (ISC) and are generated by `tools/gen_icons.py`; Inter
UI fonts are built by `tools/gen_fonts.sh`; samples and the application icon are
generated by `tools/gen_samples.py`.

## Printing protocols

- **Fichero D11S**: per page `10 FF 10 00 <density>`, `10 FF 84 <media>`,
  12 wake-up bytes, `10 FF FE 01`, header `1D 76 30 00 0C 00 hLo hHi`,
  rows of 12 bytes MSB-first, `1D 0C`, `10 FF FE 45`. Stop: `10 FF FE 45`.
- **Cat**: frames `51 78 cmd 00 len 00 payload crc FF` with CRC8 from a table.
  A row is RLE-encoded when it fits in <= 48 bytes, otherwise raw `0xA2`
  LSB-first. Density energies: 0x3000 (light), 0x8000 (normal), 0xFFFF (dark).
  Stop: command `A6` with a zero array.

Streams are compared byte for byte in `tests/test_protocols.cpp` and against the
fake transport in `tests/test_print_job.cpp`.

## Configuration and environment variables

- Configuration: `$XDG_CONFIG_HOME/thermoprint/config.json`, fallback
  `$HOME/.config/thermoprint/config.json`.
- Log: `$XDG_STATE_HOME/thermoprint/app.log`, fallback
  `$HOME/.local/state/thermoprint/app.log`.
- `THERMOPRINT_FB_DEVICE`, `LV_LINUX_FBDEV_DEVICE` - framebuffer device
  (default `fb_st7789v` found in `/proc/fb`).
- `THERMOPRINT_KEY_DEVICE` - keyboard evdev device.
- `THERMOPRINT_ASSETS` - assets directory.
- `THERMOPRINT_FAKE_FAULT=timeout|disconnect|error`,
  `THERMOPRINT_FAKE_FAIL_AFTER`, `THERMOPRINT_FAKE_DELAY_MS` - fake printer
  fault injection.

## Tests

```bash
make test
```

`tests/run_tests.sh` builds and runs `test_core` (bitmap, themes, i18n, config
with paths independent of `$HOME`, log, UTF-8/CP1250 text files, text layout,
four font families, pagination, alignment, font errors, image filters and PBM
golden bitmaps in `tests/golden/`), `test_protocols` (exact Fichero and Cat
streams, copies, density, media, stop) and `test_print_job` (success, progress,
cancel with stop command, write error, disconnect, no response, render error,
restart). Finally it validates the `.desktop` file, 256 x 256 icon, wrapper,
320 x 170 snapshot dimensions as well as `--help` and `--version`.

To update the golden bitmaps after an intentional rendering change:

```bash
./build/host/tests/test_core --update-golden
```

The application requires no root privileges or `sudo` and does not connect to
the network.
