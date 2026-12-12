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
