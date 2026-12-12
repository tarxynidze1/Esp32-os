# TRXN Pocket OS

![Firmware gallery](gallery.png)

## Navigation

Hold OK on the home screen. The fourth setting cycles through Orbit, List and Grid. Orbit shows the adjacent apps above and below a 24 px mark. List keeps the six tools visible. Grid keeps the same up and down order as List. Left and right change pages in every layout. Each page retains its selection until reboot.

![Launcher studies and settings](launcher.png)

The old preference bytes at 320 and 321 retain their format. Byte 322 stores a tagged layout value. An unrecognized value selects Orbit. Paper reverses the portrait palette. The landscape renderer retains its own contrast and hit feedback. Dim and Dim 60s use the SSD1306 dim command.

## Pixel grid

| Element | Geometry |
| --- | --- |
| Portrait viewport | 64 × 128, usually 2 px horizontal inset |
| Heading | 5 × 7 uppercase cut, 6 px advance, top at y=3 |
| Body | GFX 5 × 7, 6 px advance, at most 10 characters per line |
| Working line | 3 × 5 numerals, 4 px advance |
| Clock | 24 × 34 digits in stacked pairs or 12 × 20 in a row |
| App icons | Independently drawn 12 × 12 and 24 × 24 versions |
| Action icons | 10 × 10 |
| Primary action | 58 × 17, 3 px corner radius, XOR highlight |
| Calculator | 14 × 14 caps, 16 px pitch, 4 columns, 5 or 6 rows |
| Notes and Wi-Fi | 5 × 8 and 3 × 5 keys, shared symbol and cursor drawing |
| Math | Four 16 px selections at 19 px intervals |

![Large, native and inverted icons, then system actions](icons.png)

![Digits, key legends, selected and pressed states and division by zero](type.png)

Animation uses elapsed milliseconds and exponential easing on the moving selections. The splash lasts 640 ms. The display scheduler leaves at least 28 ms between active frames and uses 100 ms on a settled launcher or 200 ms when idle dimming is active. Input polling continues between redraws.

## Framebuffer checks

The comparison alternates the original and updated views in each pair. The baseline is main at a604161. The horizontal captures below include both maps and the pause view. All captures use the sketch's page buffer via Adafruit GFX and WebAssembly. Sensor, network and BLE states are simulated. Time, motion and game state vary between runs.

![Before and after](comparison.png)

![Classic and Foundry](arena.png)

## Reproduction

Run from the root with PlatformIO, Emscripten 3.1.74, Node, Playwright and Chromium installed. Set CHROMIUM when using a system executable. The specimen build exposes additional diagnostic pages. Build again without PROOF to generate the normal standalone file.

```sh
pio run
GFX=1 sh tests/run.sh
PROOF=1 sh sim/build.sh
node sim/smoke.cjs /tmp/specimens
sh sim/build.sh
node sim/smoke.cjs /tmp/portrait
PAPER=1 node sim/smoke.cjs /tmp/paper
```

The optional GFX pass repeats the host suite with Adafruit GFX in place of the display double. Both passes enable ASan and UBSan. Playwright loads the generated HTML into an offline context, verifies the calculator grid, visits all eleven apps, switches both maps and checks input, including a tap across a 100 ms frame.
