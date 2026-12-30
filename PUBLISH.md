# Application Store Publish Record

Keep this file in the application project root. Update it when package
metadata, listing copy, assets, privacy choices, or submission status changes.

Portal: <https://dev.cardputer.cc/#/upload>

## Package

- Debian package path: `dist/thermoprint_0.4.1_arm64.deb` (built 2026-12-21 with the AArch64 cross toolchain)
- Package: `thermoprint`
- Version: `0.4.1`
- Architecture: `arm64`
- Maintainer: `Publius <liptoon@gmail.com>`
- APPLaunch desktop path: `/usr/share/APPLaunch/applications/thermoprint.desktop`
- Executable path: `/usr/share/APPLaunch/bin/thermoprint` (wrapper `bin/run-thermoprint`)

## Source and Ownership

- Public source repository: `https://github.com/Liptoon/cardputerzero-thermoprint`
- Expected GitHub uploader/owner: `Liptoon`
- Hide uploader email: `true`

## Listing

- Application name: `ThermoPrint`
- One-line summary (maximum 80 characters): `Print text and images on Fichero D11S and Cat thermal printers`
- Description: `Natywna aplikacja graficzna na Cardputer Zero do drukowania tekstu i obrazów na drukarce etykiet Fichero D11S oraz drukarkach Cat. Edytor tekstu z polskimi znakami, podgląd wydruku, filtry obrazów (dopasowanie, obrót, jasność, kontrast, negatyw, próg, dithering), trzy motywy, język polski i angielski. Obsługa wyłącznie z klawiatury, bez dotyku.`
- Categories (1-2 from store enum): `Hardware & IoT`
- License: `MIT` (own code); DejaVu and Inter fonts keep their bundled licenses in `assets/fonts/`; Lucide UI icons are ISC
- Share code: `THPR`
- Author: `Publius` (GitHub `Liptoon`)
- Permissions: `additional_hardware: true`; camera, microphone, IMU, network, background service and external display `false`

## Assets

- 256 x 256 source icon: `applaunch/share/images/thermoprint.png`
- Icon packaged in `.deb`: `share/images/thermoprint.png`
- Screenshot 1 (320 x 170): `store/screenshots/01-start-graphite-pl.png`
- Screenshot 2 (320 x 170): `store/screenshots/02-text-edit-pl.png`
- Screenshot 3 (320 x 170): `store/screenshots/03-text-preview-pl.png`
- Screenshot 4 (320 x 170): `store/screenshots/04-image-graphite-pl.png`
- Screenshot 5 (320 x 170): `store/screenshots/05-settings-graphite-pl.png`
- Screenshot 6 (320 x 170): `store/screenshots/06-print-progress-pl.png`

## Preflight

- [x] `.deb` exists and can be parsed.
- [x] Control fields contain Package, Version, Architecture, and Maintainer.
- [x] Architecture is appropriate for the package (`arm64` for native binaries).
- [x] APPLaunch `.desktop`, executable, and PNG icon exist inside the package.
- [x] Package name ownership and update version are valid.
- [x] Listing copy and categories have been reviewed.
- [x] Six clean 320 x 170 screenshots exist.
- [x] No credentials, tokens, or private server details are embedded.
- [x] The user explicitly approved external submission.

## Submission Result

- Status: `PR open - waiting for device video comment and maintainer review`
- Submitted at: 2026-12-27
- Portal message: none
- Actions URL: none
- Tracking or pull-request URL: https://github.com/CardputerZero/packages/pull/2028
