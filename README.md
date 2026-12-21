# ThermoPrint dla Cardputer Zero

Natywna aplikacja graficzna LVGL 9.5 (ekran 320 x 170, Linux framebuffer,
klawiatura, bez dotyku) do drukowania tekstu i obrazów na drukarce etykiet
Fichero D11S oraz drukarkach rolkowych Cat. Uruchamiana z APPLaunch.

## Co robi

- Edytor tekstu z klawiatury oraz wczytywanie plików tekstowych (UTF-8,
  awaryjnie CP1250; BOM i CRLF są normalizowane).
- Wyrównanie lewo/środek/prawo, cztery rodziny czcionek DejaVu (Sans, Sans
  Condensed, Sans Mono, Serif) w wersji zwykłej i pogrubionej, trzy rozmiary,
  liczba kopii 1-9.
- Etykiety Fichero D11S 30 x 14 mm, 50 x 14 mm oraz własna długość w mm
  (20-120 mm), orientacja dłuższą/krótszą krawędzią, typ nośnika (przerwa,
  czarny znacznik, ciągły), paginacja i podgląd kolejnych stron.
- Obrazy PNG, JPG i BMP: dopasowanie contain/cover, obrót 0/90/180/270,
  jasność, kontrast, negatyw, próg oraz dithering: Floyd-Steinberg, Atkinson,
  halftone, próg i brak. Filtry dotyczą tylko obrazów.
- Drukarki: automatyczne skanowanie po uruchomieniu (ciągłe wykrywanie BLE,
  dopóki brak połączenia; można wyłączyć w Ustawieniach), wyszukiwanie i
  łączenie przez BlueZ D-Bus (BLE GATT) oraz RFCOMM (SPP), status, test
  wydruku, diagnostyka i dziennik. Demo drukarki są pod diagnostyką i można je
  ukryć w Ustawieniach.
- Trzy motywy zmieniane na żywo: Papier na graficie (domyślny), Jasny
  papierowy, Monochromatyczny.
- Język polski i angielski, domyślnie z systemu, z ręcznym przełącznikiem.
  Font UI: Inter z polskimi znakami.
- Numer wersji widoczny w nagłówku ekranu Ustawienia oraz w `--version`.

## Public API

Publiczny interfejs aplikacji obejmuje:

- CLI: `thermoprint [--help|-h] [--version]`; kod wyjścia `0` dla sukcesu,
  `2` dla nieznanej opcji.
- Zmienne środowiskowe opisane w sekcji „Konfiguracja i zmienne
  środowiskowe”.
- Format pliku `config.json` (UTF-8) z kluczami: `theme`, `language`,
  `last_printer`, `browser_dir`, `autoscan`, `autoconnect`, `show_demo`, `text_font`, `text_bold`,
  `text_size`, `text_align`, `copies`, `label_preset`, `label_custom_mm`,
  `label_portrait`, `paper_type`, `density`, `image_fit`, `image_rotate`,
  `image_brightness`, `image_contrast`, `image_threshold`, `image_invert`,
  `image_dither`. Wartości liczbowe poza zakresem są przycinane do
  dozwolonego przedziału.

## Wersjonowanie

Projekt stosuje Semantic Versioning 2.0.0 ([specyfikacja](https://semver.org/)).
Jedynym źródłem wersji jest plik `VERSION`; Makefile, `--version`, nagłówek
ekranu Ustawienia, testy i skrypty wdrożeniowe korzystają z niego. Historia
wydań znajduje się w `CHANGELOG.md`. W fazie `0.y.z` interfejs publiczny
może się zmieniać, a każdy wydany zestaw zmian podnosi numer MINOR (PATCH
pozostaje 0).

## Sterowanie

| Klawisz | Działanie |
|---|---|
| Strzałki (także QWERTY-WASD poza edytorem) | nawigacja fokusem |
| Enter | zatwierdzenie / wybór |
| Tab | przełączanie Edytuj / Podgląd |
| Esc (krótko) | cofnięcie |
| Esc (długo, >= 700 ms) | wyjście z aplikacji |
| Ctrl+P | ekran drukowania |
| Ctrl+O | przeglądarka tekstów lub obrazów |
| Ctrl+S | zapis tekstu (`thermoprint.txt` na kartę SD lub do katalogu domowego) |
| Ctrl+Space | paleta znaków specjalnych (w edytorze) |
| Backspace | usuwanie w edytorze, poza edytorem powrót |

W edytorze znaki są wpisywane bezpośrednio, Enter dodaje nową linię.
Własne kody klawiszy Cardputer Zero (strzałki, Fn, Ctrl) są w
`platform/keypad.cpp` i wymagają potwierdzenia na urządzeniu.

## Budowanie

Wymagania hosta: `g++`, `cmake`, `make`, `libsystemd` (nagłówki), `libbluetooth`
(nagłówki), `python3` z PIL do regeneracji zasobów, opcjonalnie ImageMagick
(`magick`) do konwersji zrzutów PPM na PNG.

```bash
./tools/fetch-lvgl.sh       # pobiera LVGL v9.5.0 do third_party/lvgl (raz po klonie)
make -j                     # build hosta: build/host/bin/thermoprint
make test                   # testy jednostkowe, protokołów, atrapy i pakowania
make preview                # 21 zrzutów 320x170 -> build/preview/shots
make check                  # walidacja .desktop, ikony i binarki
make device                 # build AArch64 (wymaga toolchainu i bibliotek)
make stage                  # drzewo pakietu w build/stage
make deb                    # pakiet .deb w dist/
```

`third_party/lvgl/` nie jest śledzony w git; `make` uruchomi skrypt
`tools/fetch-lvgl.sh` sam, jeśli katalogu brakuje.

### Build AArch64 i pakiet .deb

Docelowe środowisko Cardputer Zero to Ubuntu 24.04 arm64 (glibc 2.39). Build
urządzenia potrzebuje toolchainu AArch64 oraz nagłówków `libsystemd` i
`libbluetooth` dla arm64. Lokalne ścieżki i adres urządzenia trzymamy w
`local.env` (ignorowanym przez git). Wzór jest w `local.env.example`:

```bash
cp local.env.example local.env
# wpisz w local.env:
#   DEVICE_CROSS_COMPILE=/sciezka/do/toolchain/bin/aarch64-buildroot-linux-gnu-
#   CROSS_SYSROOT=/sciezka/do/sysroot
#   CARDPUTER_HOST=user@host
make device
make deb
# dist/thermoprint_0.4.1_arm64.deb
```

`Makefile` sam wczytuje `local.env`, więc wartości można też podać z linii
poleceń albo przez zmienne środowiskowe. `CROSS_SYSROOT` to katalog główny z
nagłówkami i bibliotekami arm64 (do linkowania dynamicznego `libsystemd` i
`libbluetooth`). Bez niego Makefile linkuje statycznie (`STATIC=1`), o ile
toolchain ma statyczne glibc.

Instalacja na urządzeniu przez SSH (wymaga konta root docelowo; skrypt sam
sprawdza architekturę i obecność APPLaunch). `tools/deploy.sh` czyta
`CARDPUTER_HOST` z `local.env`; `--host` nadal nadpisuje wartość:

```bash
tools/deploy.sh
# albo bez przebudowy:
tools/deploy.sh --no-build
# albo jawnie inny cel:
tools/deploy.sh --host user@host
```

Po instalacji wpis ThermoPrint pojawia się w karuzeli APPLaunch. Skrypt
`tools/check-launcher.sh` uruchomiony na urządzeniu pokazuje stan pakietu,
wpisu, bibliotek, Bluetooth, framebuffera i klawiatury.

Hostowy build LVGL używa framebuffera linuksowego (`platform/display.cpp`),
a zrzuty ekranu generuje bezsprzętowy harness `tests/preview_screens.cpp`
(offscreen, ten sam kod UI). Nagłówków SDL2 w środowisku nie ma.

### Zasoby

`third_party/` zawiera LVGL v9.5.0 (pobierane skryptem `tools/fetch-lvgl.sh`)
oraz biblioteki nagłówkowe `stb_image`, `stb_image_resize2` i `stb_truetype`. Czcionki druku (DejaVu) i Inter są w
`assets/fonts/` wraz z licencjami. Ikony UI pochodzą z Lucide (ISC) i są
generowane przez `tools/gen_icons.py`; fonty UI Inter buduje
`tools/gen_fonts.sh`; przykłady i ikonę aplikacji generuje `tools/gen_samples.py`.

## Protokoły druku

- **Fichero D11S**: na stronę `10 FF 10 00 <gęstość>`, `10 FF 84 <nośnik>`,
  12 bajtów wybudzenia, `10 FF FE 01`, nagłówek `1D 76 30 00 0C 00 hLo hHi`,
  wiersze 12 bajtów MSB-first, `1D 0C`, `10 FF FE 45`. Zatrzymanie: `10 FF FE 45`.
- **Cat**: ramki `51 78 cmd 00 len 00 payload crc FF` z CRC8 z tabeli. Wiersz
  jest kodowany RLE, gdy zajmuje <= 48 bajtów, w przeciwnym razie raw `0xA2`
  LSB-first. Energie gęstości: 0x3000 (jasna), 0x8000 (normalna), 0xFFFF
  (ciemna). Zatrzymanie: komenda `A6` z zerową tablicą.

Strumienie są porównywane bajt w bajt w `tests/test_protocols.cpp` oraz z
atrapą w `tests/test_print_job.cpp`.

## Konfiguracja i zmienne środowiskowe

- Konfiguracja: `$XDG_CONFIG_HOME/thermoprint/config.json`, awaryjnie
  `$HOME/.config/thermoprint/config.json`.
- Dziennik: `$XDG_STATE_HOME/thermoprint/app.log`, awaryjnie
  `$HOME/.local/state/thermoprint/app.log`.
- `THERMOPRINT_FB_DEVICE`, `LV_LINUX_FBDEV_DEVICE` - urządzenie framebuffera
  (domyślnie `fb_st7789v` znaleziony w `/proc/fb`).
- `THERMOPRINT_KEY_DEVICE` - urządzenie evdev klawiatury.
- `THERMOPRINT_ASSETS` - katalog zasobów.
- `THERMOPRINT_FAKE_FAULT=timeout|disconnect|error`,
  `THERMOPRINT_FAKE_FAIL_AFTER`, `THERMOPRINT_FAKE_DELAY_MS` - symulacja błędów
  atrapy drukarki.

## Testy

```bash
make test
```

`tests/run_tests.sh` buduje i uruchamia `test_core` (bitmapa, motywy, i18n,
konfiguracja ze ścieżkami bez `$HOME`, dziennik, pliki tekstowe UTF-8/CP1250,
układ tekstu, cztery rodziny czcionek, paginacja, wyrównanie, błędy czcionek,
filtry obrazów i golden-bitmapy PBM w `tests/golden/`), `test_protocols`
(dokładne strumienie Fichero i Cat, kopie, gęstość, nośnik, zatrzymanie) oraz
`test_print_job` (sukces, postęp, anulowanie z komendą stop, błąd zapisu,
rozłączenie, brak odpowiedzi, błąd renderu, ponowny start). Na końcu waliduje
`.desktop`, ikonę 256 x 256, wrapper, wymiary zrzutów 320 x 170 oraz `--help`
i `--version`.

Aby zaktualizować golden-bitmapy po świadomej zmianie renderowania:

```bash
./build/host/tests/test_core --update-golden
```

## Ograniczenia

Warstwa transportu i protokoły są sprawdzone na atrapie oraz testach
bajtowych. Przed publikacją nowej wersji wykonaj test na urządzeniu z
prawdziwą drukarką (skanowanie, połączenie, wydruk tekstu i obrazu).

## Pakowanie i publikacja

Pliki APPLaunch: `applaunch/applications/thermoprint.desktop`,
`applaunch/bin/run-thermoprint`, `applaunch/share/images/thermoprint.png`
(256 x 256) oraz metadane `app-builder.json`. Zrzuty do sklepu są w
`store/screenshots/`. Status publikacji i lista kontrolna są w `PUBLISH.md`.
Pakiet `.deb` jest budowany lokalnie (`make deb`) i nie został jeszcze
opublikowany w sklepie.

Aplikacja nie wymaga uprawnień roota ani `sudo` i nie łączy się z siecią.
