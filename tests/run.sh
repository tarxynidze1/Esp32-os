#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT
# Replace hardware includes with the host doubles from hardware.h.
for name in Arduino Wire Adafruit_GFX Adafruit_SSD1306 EEPROM WiFi WebServer esp_sntp BLESecurity BLEDevice BLEUtils BLEServer BLEHIDDevice HIDTypes; do
  touch "$tmp/$name.h"
done
g++ -std=c++11 -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all -I"$tmp" regression.cpp -o "$tmp/check"
"$tmp/check"
if [ "${GFX:-}" = 1 ]; then
  gfx="../.pio/libdeps/esp32-c3-supermini/Adafruit GFX Library"
  for name in Print Adafruit_I2CDevice Adafruit_SPIDevice; do touch "$tmp/$name.h"; done
  g++ -std=c++14 -DSIM_DISPLAY -DARDUINO=10819 -O1 -g -no-pie \
    -fsanitize=address,undefined -fno-sanitize-recover=all -I"$gfx" -I"$tmp" regression.cpp -o "$tmp/gfx"
  "$tmp/gfx"
fi
