# ESP32 OS

Arduino firmware for an ESP32-C3 SuperMini with 4 MB flash. The menu includes a clock, calculator, Wi-Fi setup, BLE mouse, accelerometer demos, notes and games.

## Hardware

| Device | Connection |
| --- | --- |
| SSD1306 OLED, 128×64 | I²C address `0x3C` |
| ADXL345 | I²C address `0x53` |
| Shared I²C bus | SDA GPIO 8 and SCL GPIO 9, 400 kHz |
| Up, down, left, right, select | GPIO 0, 1, 3, 4, 5 respectively, each switched to GND with internal pull-up |

The CPU runs at 160 MHz. Rendering is scheduled at least 16 ms apart. Transferring a full 1024-byte frame at 400 kHz takes over 23 ms, so actual frame rate depends on the bus and app.

## Build and upload

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html) and run these commands in the repository root.

```sh
pio run
pio run --target upload
```

The project uses the ESP32-C3 DevKitM-1 board profile with the SuperMini pins above, Arduino-ESP32 2.0.17 and the 3 MB Huge APP partition layout without OTA. Back up important flash data before changing partition layouts. The default 1.25 MB application partition is too small for this build.

For Arduino IDE, put `Esp32os.ino` and `PocketUI.h` together in an `Esp32os` directory, install the core and libraries listed in `platformio.ini`, select ESP32C3 Dev Module, 4 MB flash and Huge APP. The tested build uses PlatformIO.

## Pocket shell

Up and down select a row. Left and right switch between Tools and Games. Each page remembers the last selection. Hold select on the home screen to adjust animations, brightness and automatic dimming after 60 seconds in the launcher. Preferences persist at EEPROM byte 320, outside the existing notes and score data.

## Controls

- Press select briefly to confirm. Hold it for 600 ms to return to the menu. In Blocks the first hold cancels placement.
- Clock uses left and right to switch between the clock, stopwatch and manual time entry. Select starts or pauses the stopwatch. Down resets it while stopped. To set local time, use up and down and confirm hours and minutes separately.
- Calculator adds decimal input, backspace, sign change and scientific mode on the bottom row. Use `f` to switch or enter `1=` as before. R, ^, S and T calculate square root, square, sine and cosine in radians.
- In Racer, Snake and Tetris, tap select to pause or resume. Racer also accepts left and right steering without a sensor. Tetris shows the next piece and its landing outline. In Blast, a cross indicates an occupied cell.
- In Math, use up and down to choose an answer. The solution appears after a wrong answer or timeout.
- In the mouse app, left cycles sensitivity. ADXL now includes a bubble level. In Notes, right toggles completion.
- In Wi-Fi, select a network. Left rescans the list. In the keyboard, use minus and plus on the bottom row to switch character pages or X to cancel. The fourth row has backspace on the left and connect on the right. Passwords support up to 63 printable ASCII characters. Leave the field blank for an open network. Select again to retry after a failed or empty scan.
- For manual time setup, stay on the network list, connect to `ESP32-C3-Clock` with the displayed AP password and open http://192.168.4.1/ . Leaving Wi-Fi closes the setup access point. A successful NTP update replaces manual time with Moscow time (UTC+3).
- In Notes, confirm the title and then the text to create a note. The check mark saves, the cross cancels and the dash enters a space.

## Tests

On Linux with g++ and the AddressSanitizer and UndefinedBehaviorSanitizer runtimes, run `./tests/run.sh`. These tests execute the sketch with simulated hardware. Verify display orientation, button timing, sensor axes, BLE pairing, Wi-Fi, NTP and persistence after reboot on the physical board.


## Browser simulator

After `pio run`, activate Emscripten (tested with 4.0.12) and run `./sim/build.sh`. Open the generated `sim/pocket.html` in a browser. The HTML embeds the same sketch and Adafruit GFX compiled to WebAssembly. The virtual board uses test doubles for GPIO, time, EEPROM, Wi-Fi and BLE. Sliders supply accelerometer input. No external connections are made. Reloading clears simulated data.

For browser smoke tests install Playwright and Chromium, then run `node sim/smoke.cjs`. Set `CHROMIUM` to use a system browser binary. An optional output directory argument saves screen captures.
