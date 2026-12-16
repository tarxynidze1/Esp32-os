#!/bin/sh
# Use the graphics library installed by pio run.
set -eu
cd "$(dirname "$0")"
gfx="../.pio/libdeps/esp32-c3-supermini/Adafruit GFX Library"
test -f "$gfx/Adafruit_GFX.cpp" || { echo "Run pio run first"; exit 1; }
tmp=$(mktemp -d)
trap 'rm -r "$tmp"' EXIT
for name in Arduino Print Adafruit_I2CDevice Adafruit_SPIDevice Wire Adafruit_SSD1306 EEPROM WiFi WebServer esp_sntp BLESecurity BLEDevice BLEUtils BLEServer BLEHIDDevice HIDTypes; do
  touch "$tmp/$name.h"
done
em++ -std=c++14 -DSIM_DISPLAY -DARDUINO=10819 -I"$tmp" -I"$gfx" ${PROOF:+-DPROOF} board.cpp -Oz --no-entry \
  -sSINGLE_FILE=1 -sENVIRONMENT=web -sEXPORTED_RUNTIME_METHODS=HEAPU8 \
  -sMODULARIZE=1 -sEXPORT_NAME=createPocketBoard \
  -sEXPORTED_FUNCTIONS=_initBoard,_frame,_pixels,_currentApp,_stored,_cancelInput${PROOF:+,_proof,_proofCount} -o "$tmp/board.js"
python3 - "$tmp/board.js" "$gfx/Adafruit_GFX.cpp" <<'PY'
import sys, json
from pathlib import Path
js, gfx = map(Path,sys.argv[1:])
license = gfx.read_text().split("*/",1)[0]+"*/"
html=Path("template.html").read_text()
# Keep the offline source view in sync with this build. Escape script delimiters.
source = json.dumps(Path("../Esp32os.ino").read_text()).replace("<", r"\u003c")
html = html.replace("/*SKETCH*/", source)
Path("pocket.html").write_text(html.replace("/*BOOT*/",license+"\n"+js.read_text()))
PY
