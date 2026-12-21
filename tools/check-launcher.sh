#!/usr/bin/env bash
# Diagnostics to run ON the CardputerZero. Read-only, no root needed.
# Shows whether the package, launcher entry, icon and binary are in place,
# how APPLaunch is started, and the Bluetooth/framebuffer devices ThermoPrint
# needs.

echo "== package =="
dpkg -s thermoprint 2>/dev/null | grep -E '^(Package|Status|Version|Architecture):' || echo "thermoprint not installed"

echo
echo "== launcher files =="
ls -l /usr/share/APPLaunch/applications/thermoprint.desktop \
      /usr/share/APPLaunch/bin/thermoprint \
      /usr/share/APPLaunch/bin/run-thermoprint \
      /usr/share/APPLaunch/share/images/thermoprint.png 2>&1

echo
echo "== desktop entry =="
cat /usr/share/APPLaunch/applications/thermoprint.desktop 2>/dev/null

echo
echo "== processes =="
ps aux | grep -i applaunch | grep -v grep || echo "no APPLaunch process found"

echo
echo "== systemd units =="
systemctl list-units --all --no-pager 2>/dev/null | grep -i applaunch || echo "no running APPLaunch unit"
systemctl list-unit-files --no-pager 2>/dev/null | grep -i applaunch || echo "no APPLaunch unit file"

echo
echo "== libraries =="
ldd /usr/share/APPLaunch/bin/thermoprint 2>&1 | grep -E 'systemd|bluetooth|not found' || echo "ldd shows no missing systemd/bluetooth libraries"

echo
echo "== bluetooth =="
systemctl status bluetooth --no-pager 2>/dev/null | head -5 || echo "no bluetooth service"
hciconfig 2>/dev/null | head -10 || echo "hciconfig not available"
busctl --system list 2>/dev/null | grep -i bluez || echo "org.bluez not on the system bus"

echo
echo "== framebuffer / keypad =="
cat /proc/fb 2>/dev/null || echo "no /proc/fb"
ls -l /dev/fb* 2>/dev/null
ls -l /dev/input/by-path/platform-3f804000.i2c-event 2>/dev/null || echo "keypad by-path missing"

echo
echo "== version hints =="
ldd --version 2>/dev/null | head -1
uname -a
