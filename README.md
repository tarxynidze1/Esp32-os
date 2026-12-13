# TRXN Pocket OS

Arduino firmware for an ESP32-C3 SuperMini with 4 MB flash. The menu includes a clock, calculator, Wi-Fi setup, BLE mouse, accelerometer demos, notes and games.

[Framebuffer gallery, design and verification](docs/design.md)

## Hardware

| Device | Connection |
| --- | --- |
| SSD1306 OLED, 128×64 | I²C address `0x3C` |
| ADXL345 | I²C address `0x53` |
| Shared I²C bus | SDA GPIO 8 and SCL GPIO 9, 400 kHz |
| Up, down, left, right, select | GPIO 0, 1, 3, 4, 5 respectively, each switched to GND with internal pull-up |

The CPU runs at 160 MHz. Active frames are scheduled at least 28 ms apart. A settled launcher refreshes every 100 ms. Transferring a full 1024-byte frame at 400 kHz takes over 23 ms, so actual frame rate depends on the bus and app.

## Build and upload

Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html) and run these commands in the repository root.

```sh
pio run
pio run --target upload
```

The project uses the ESP32-C3 DevKitM-1 board profile with the SuperMini pins above, Arduino-ESP32 2.0.17 and the 3 MB Huge APP partition layout without OTA. Back up important flash data before changing partition layouts. The default 1.25 MB application partition is too small for this build.

### Arduino IDE

1. Download [Esp32os.ino](Esp32os.ino) with **Download raw file**. Open it in Arduino IDE and accept the prompt to create an `Esp32os` folder. This is the only project file needed for the board.
2. In Boards Manager install **esp32 by Espressif Systems 2.0.17**. In Library Manager install **Adafruit GFX Library 1.12.1**, **Adafruit SSD1306 2.5.15** and **Adafruit BusIO 1.17.4**.
3. Select **ESP32C3 Dev Module**, **160 MHz**, **4 MB** and **Huge APP (3MB No OTA/1MB SPIFFS)**. Click **Verify** before uploading.

## Pocket shell

Up and down select a row. Left and right switch between Tools and Games. Each page remembers the last selection. Hold select on the home screen to adjust animations, brightness and automatic dimming after 60 seconds in the launcher. Paper switches the portrait palette. System shows available heap on hardware. The fourth setting changes the launcher between Orbit, List and Grid. Bytes 320–321 keep the original preferences. Byte 322 saves the layout. Existing notes and records keep their offsets.

## Controls

- Press select briefly to confirm. Hold it for 600 ms to return to the menu.
- Clock uses left and right to switch between the clock, stopwatch, manual time entry and a countdown. Up/down switch the clock face, adjust the timer from 1 to 99 minutes or change a time field. Up stores the current lap while the stopwatch runs. Select starts or pauses the stopwatch. Down resets it while stopped. To set local time, use up and down and confirm hours and minutes separately.
- Calculator has 20 keys in basic mode and 24 in scientific mode. The `ƒx` key switches layouts. Entering `1=` still opens scientific mode. The top row adds square root, square, sine and cosine in radians. AC clears the display and returns to the basic layout. Press up from the top row to see the last five successful calculations in RAM. Up selects older entries, down selects newer ones, left cancels and select recalls a result.
- Racer starts with select or a steering key. Steer with left/right or the accelerometer. Hold up to accelerate or down to brake. Each car passed scores one point. PASSED shows your current count and BEST is your record.
- Snake starts with any key. Apples collected within five seconds score two points, then one. The bar under the score shows the remaining bonus time.
- Tetris uses a shuffled bag of seven pieces. Hold left/right to shift repeatedly. Up rotates, down speeds the drop. Four corner dots show each landing cell. A line earns ten points and fills one of the five level marks. Clearing five advances the level. Near the floor, rotations lift only as far as needed to fit without overlapping the stack.
- In Racer, Snake and Tetris, tap select to pause, resume or retry.
- DOOM opens the ARENA selector in 128×64 landscape. The dome identifies Classic and the gantry identifies Foundry. Left/right switch between the original Classic map and Foundry. Select starts the game. Use up/down to turn and left/right to move. Tap select for the game action. Press up and down together to pause and view the map. Select resumes.
- In Math, choose an answer with up or down and press select within 15 seconds. After a mistake the cross marks the answer you chose and the check mark shows the solution. The middle line shows an equivalent calculation. RUN counts consecutive correct answers. The fraction counts correct answers across all attempts since boot.
- In the mouse app, left cycles sensitivity. Press up and down together while connected to set neutral tilt. ADXL now includes a bubble level. In Notes, right toggles completion.
- In Wi-Fi, select a network. Left rescans the list. In the keyboard, use the two arrows on the bottom row to switch character pages or X to cancel. The fourth row has backspace on the left and connect on the right. Passwords support up to 63 printable ASCII characters. Open networks connect directly. After a failed connection, select retries the same network and left rescans. A locked network asks for a fresh password.
- For manual time setup, stay on the network list, connect to `ESP32-C3-Clock` with the displayed AP password and open http://192.168.4.1/ . Leaving Wi-Fi closes the setup access point. A successful NTP update replaces manual time with Moscow time (UTC+3).
- In Notes, confirm the title and then the text to create a note. The check mark saves, the cross cancels and the dash enters a space.

## Tests

On Linux with g++ and the AddressSanitizer and UndefinedBehaviorSanitizer runtimes, run `./tests/run.sh`. These tests execute the sketch with simulated hardware. Verify display orientation, button timing, sensor axes, BLE pairing, Wi-Fi, NTP and persistence after reboot on the physical board.


The level view supports setting a relative zero with up and down together. BLE calibration has a separate zero.

## Browser simulator

After `pio run`, activate Emscripten (tested with 3.1.74) and run `./sim/build.sh`. Open the generated `sim/pocket.html` in a browser. The HTML embeds the same sketch and Adafruit GFX compiled to WebAssembly. The virtual board uses test doubles for GPIO, time, EEPROM, Wi-Fi and BLE. Sliders supply accelerometer input. Uncheck ADXL345 to simulate a missing device. The source link opens the exact embedded Esp32os.ino as plain text in a new tab. No external connections are made. Reloading clears simulated data.

For browser smoke tests install Playwright and Chromium, then run `node sim/smoke.cjs`. Set `CHROMIUM` to use a system browser binary. An optional output directory argument saves screen captures.

### Motion and verification

Focus follows the selected item immediately, including reversals and wrap. Orbit movement uses 140 ms ease-out and screen changes use 168 ms. OK acts on the logical selection when released. Hold a direction for 360 ms to repeat supported navigation at 126 ms intervals. Horizontal shortcuts on the launcher and Notes list are single actions. Motion off snaps to the destination. GPIO falling edges are latched during OLED transfers. Multiple edges of one button between polls coalesce. The display skips unchanged frames using a 1 KiB copy. A second 1 KiB buffer keeps the outgoing page during transitions.

After building the simulator, run `node sim/motion.cjs frames` to capture a sequence at 28 ms intervals and check the list highlight on reversal and wrap. Run `PAPER=1 node sim/smoke.cjs` for the light palette. Simulated frame timing does not measure physical OLED performance.

### App screen tests

Run `node sim/interiors.cjs` to navigate all 11 apps in Chromium. Pass an output directory to capture every frame at 28 ms intervals. The test samples the actual OLED pixels for list, keypad, dialog and map movement. It checks immediate reversals in Calculator, Notes, Wi-Fi and Math.

For boundary cases build with `PROOF=1 ./sim/build.sh`, then run `node sim/smoke.cjs specimens`. The extra screens include a full editor, a four-digit score, an exponential result, a network timeout and two different 63-character passwords that must render identically. Rebuild with `./sim/build.sh` to omit the test fixtures from the standalone HTML.

### App screens

![Clock, timer, Notes, Wi-Fi, Mouse, Level, Racer, Tetris, Snake, Math and the landscape arena](docs/apps.png)

These captures show the OLED output at 4× scale. Each portrait view uses 64 × 128 pixels. The three landscape views use 128 × 64 pixels.

The original sketch shares graphics data with [Doom Nano by David Ruiz](https://github.com/daveruiz/doom-nano/tree/234640478b38f16558b34b543ef6ff14b72e3fb2). The upstream README credits third-party sprites. The new skyline landmarks, case and pack artwork are drawn directly in this project.

With a PROOF simulator build, the smoke test captures the seven block previews, a floor rotation position, a game-over screen, the two skylines with the new pickups and a high-score race (pages 35–46).
