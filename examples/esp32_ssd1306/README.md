# tinyGraphics on ESP32 + SSD1306 (I2C)

A classic-ESP32 firmware example. tinyGraphics renders a bordered frame, a
bouncing filled ball and a spinning wireframe triangle into its normal RGB565
`frameBuffer`. `tinyWindowPresent()` then converts each frame to 1 bit per pixel
and sends it to an SSD1306 OLED over I2C.

> **Status:** this example has been compiled and linked for `esp32` with
> ESP-IDF v5.5.6. It has **not** been flashed or run on hardware. The wiring
> and address below are assumptions, not values confirmed on a real board.

## Layout

| Path | What it is |
|------|------------|
| `display_backend.h`, `src/window/display_backend.c` | Portable display backend: a `tinyWindowBackend` that forwards frames to an injected driver |
| `src/display/ssd1306.[ch]` | Portable SSD1306 driver: monochrome conversion, page packing, command stream, injectable transport (no SDK) |
| `ports/esp-idf/tinygraphics/` | ESP-IDF component `tinygraphics` (explicit source list) plus `tiny_esp32_i2c.[ch]`, the only SDK-dependent code |
| `examples/esp32_ssd1306/` | This project: `app_main`, menuconfig options, `sdkconfig.defaults` |

## Default configuration (`idf.py menuconfig` → "tinyGraphics SSD1306 example")

| Option | Default | Notes |
|--------|---------|-------|
| SDA / SCL GPIO | 21 / 22 | Usual ESP32 DevKit pins (assumed). GPIO34–39 are input-only, so they are rejected. |
| I2C controller | 0 | |
| Address | `0x3C` | Some modules use `0x3D`. The address is never probed. |
| SCL frequency | 400 kHz | Accepted range: 10–400 kHz |
| Per-transaction timeout | 100 ms | A full 128x64 frame is 1025 bytes, about 26 ms at 400 kHz |
| Internal pull-ups | on | These are weak. Most modules already have external pull-ups. |
| Panel | 128x64 | 128x32 is also supported. Other sizes are rejected. |
| Monochrome threshold | 128 | A pixel lights if its BT.601 luma is >= the threshold (1..255) |
| Rotate 180 | off | |
| Frame period | 40 ms | Uses `xTaskDelayUntil`, so the task always yields |
| Render task stack | 8192 B | |

No PSRAM is needed. `sdkconfig.defaults` sets `CONFIG_IDF_TARGET="esp32"` and
`CONFIG_FREERTOS_HZ=1000`, and leaves everything else at the IDF defaults.

## Build

```sh
. $IDF_PATH/export.sh                 # ESP-IDF v5.5.6
cd examples/esp32_ssd1306
idf.py set-target esp32
idf.py build
idf.py size
```

The same build in the official container (this is how it was verified):

```sh
docker run --rm -v "$PWD":/project -w /project/examples/esp32_ssd1306 \
  espressif/idf:v5.5.6@sha256:bf72fe7a15c22849a9a94147301165a545fb8905d97c176cf748e3e4614cac84 \
  sh -c 'idf.py set-target esp32 && idf.py build && idf.py size'
```

Run `idf.py -p PORT flash monitor` only after you have checked your wiring and
address against the options above.

## Runtime behaviour

* **Start-up:** the example allocates the renderContext and frameBuffer, sets
  up the I2C bus and device (no probing), sends the SSD1306 init sequence,
  blanks GDDRAM and turns the display on. If any step fails, it logs the reason
  (with `esp_err_to_name` where relevant), releases everything it acquired and
  deletes its task. It does not retry.
* **Each frame:** draw, then `tinyWindowPresent` (a column/page window command
  plus one 1025-byte data write), then `xTaskDelayUntil`. Every 250 frames it
  logs the FPS, the task stack high-water mark and heap statistics.
* **Transfer failure:** the display backend latches the error and
  `tinyWindowShouldClose` becomes true. The loop then exits and logs the
  backend error, the driver code and the last I2C `esp_err_t`. Cleanup runs:
  `DISPLAY OFF` (best effort), then the I2C device and bus are released and
  the buffers freed.

## Memory (classic ESP32, 128x64)

These figures come from the v5.5.6 build. The `sizeof` values were compiled with this project's exact xtensa flags; static sections come from `idf.py size`.

| Item | Bytes | Where |
|------|-------|-------|
| RGB565 colour buffer (`sizeof(pixelBuffer)` = 2) | 16,384 | heap (`createFrameBuffer`) |
| depth buffer (`sizeof(int)` = 4) | 32,768 | heap |
| `frameBuffer` struct | 16 | heap |
| `renderContext` (holds a 256-entry, 20-byte `Event` queue) | 5,256 | heap |
| scene object array, allocated on first draw (128 × `sizeof(renderedObject)` = 24) | 3,072 | heap |
| display backend state | under 64 | heap (one allocation at init) |
| `tinyWindow` | 32 | heap |
| `tinySsd1306` `s_oled` (holds the 1 + 1024 byte transmit buffer) | 1,064 | `.bss` |
| `tinyEsp32I2c` `s_i2c` | 16 | `.bss` |
| render task stack | 8,192 | heap (FreeRTOS) |
| I2C driver bus/device objects | owned by ESP-IDF | heap |

The tinyGraphics allocations add up to about 57.5 KB of heap plus the 8 KB stack. The whole image uses 13,060 B of static DRAM (`.data` 9,796 + `.bss` 3,264) out of 180,736, 53,547 B of IRAM, and its total image size is 172,301 B. No PSRAM is used: `CONFIG_SPIRAM` is not set, and the ELF contains no `esp_psram`/`spiram` symbols.

The renderer also does a short-lived `malloc`/`free` of 24 bytes for each `render*2D` call. This is existing tinyGraphics behaviour (`newLineObject` and similar functions). None of these figures, including free heap and stack high-water mark, have been measured on a device. The example logs them at runtime.
