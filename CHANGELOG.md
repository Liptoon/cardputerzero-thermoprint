# Changelog

All notable changes to ThermoPrint are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project uses [Semantic Versioning 2.0.0](https://semver.org/).

## [0.4.1] - 2026-12-20

### Fixed

- Auto-scan keeps BlueZ discovery active while disconnected instead of opening
  a short 2.5 s window every few seconds, so a printer powered on later is
  found and connected without opening the printer menu. The status pill shows
  "Scanning…" during auto-scan.
- Print screen tracks transfer progress and finishes when all job data has
  been sent. The printer completion/ready notification is no longer required,
  matching the printer protocol where the signal may never arrive.

## [0.4.0] - 2026-12-20

### Added

- Auto-scan option in Settings: when enabled, the printer list is scanned at
  launch and periodically while disconnected, so a printer powered on later is
  found and connected without pressing Scan.
- Auto-connect is suppressed after a manual disconnect or failed automatic
  connection until the user reconnects or toggles auto-connect.

### Fixed

- Start-up scan no longer misses printers that advertise later or are switched
  on after the application launches.

## [0.3.0] - 2026-12-20

### Added

- Automatic printer scan immediately on application launch, independent of the
  auto-connect option.
- Demo devices are listed below Diagnostics, and a new "Show demo" setting
  hides them from the printer list and default printer choices.

### Changed

- Demo devices no longer appear above real printers or the Diagnostics entry.

## [0.2.0] - 2026-12-20

### Added

- Auto-connect option in Settings: starts a scan on launch and connects to the
  first real printer found; can be disabled.
- Application version shown in the Settings header and through `--version`.

### Fixed

- UI state, printer list, and print progress are now refreshed by the main
  loop instead of waiting for a screen change.
- Cardputer Zero keyboard mapping for letters and the SYM layer.
- BLE connection on MX10/Cat printers: wait for GATT service discovery and
  retry transient connection failures.
- Polish diacritics inserted from the character palette are now encoded as
  UTF-8 in the text editor.

## [0.1.0] - 2026-12-18

### Added

- Initial development release: text editor and text preview with DejaVu
  fonts, image processing with dithering, Fichero D11S and Cat print
  protocols, BlueZ BLE/SPP transports, file browser, three themes, Polish and
  English UI, diagnostics, and APPLaunch packaging.
