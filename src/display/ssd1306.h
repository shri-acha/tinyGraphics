#pragma once
/*
 * Portable SSD1306 (monochrome OLED) display driver for tinyGraphics.
 *
 * Pure C, no SDK dependency. Bytes reach the panel through an injected
 * transport (tinySsd1306Transport) so the exact command/data stream can be
 * verified on a host; the ESP-IDF I2C transport lives in
 * ports/esp-idf/tinygraphics/.
 *
 * Supported geometry: width 128, height 64 or 32 (the two common modules).
 * Everything else is rejected with TINY_SSD1306_ERR_CONFIG.
 *
 * Monochrome policy (deterministic, integer only):
 *   R8 = (R5 << 3) | (R5 >> 2), G8 = (G6 << 2) | (G6 >> 4), B8 = (B5 << 3) | (B5 >> 2)
 *   luma = (77 * R8 + 150 * G8 + 29 * B8 + 128) >> 8          (0..255, BT.601)
 *   pixel is ON (lit) iff luma >= threshold, threshold in 1..255.
 *   Black (0x0000) is therefore always OFF and white (0xFFFF) always ON.
 *
 * GDDRAM packing (horizontal addressing mode):
 *   page p = y / 8, bit b = y % 8 (bit 0 = top row of the page),
 *   byte index = p * width + x. A full 128x64 frame is 1024 bytes.
 *
 * I2C framing (what each transport write() call carries):
 *   command stream: 0x00, cmd, cmd, ...
 *   data stream:    0x40, gddram bytes...
 */
#include <stddef.h>
#include <stdint.h>
#include "../../display_backend.h"

#ifdef __cplusplus
extern "C" {
#endif

#define TINY_SSD1306_MAX_WIDTH   128
#define TINY_SSD1306_MAX_HEIGHT  64
#define TINY_SSD1306_MAX_PAGES   (TINY_SSD1306_MAX_HEIGHT / 8)
#define TINY_SSD1306_FRAME_BYTES (TINY_SSD1306_MAX_WIDTH * TINY_SSD1306_MAX_PAGES)

#define TINY_SSD1306_CTRL_CMD    0x00
#define TINY_SSD1306_CTRL_DATA   0x40

/* Driver error codes (returned by tinySsd1306* and by the driver ops). */
#define TINY_SSD1306_OK              0
#define TINY_SSD1306_ERR_ARG        -1  /* NULL pointer */
#define TINY_SSD1306_ERR_CONFIG     -2  /* unsupported geometry / threshold / missing transport */
#define TINY_SSD1306_ERR_SIZE       -3  /* frame or buffer size mismatch */
#define TINY_SSD1306_ERR_TRANSPORT  -4  /* transport write returned non-zero */
#define TINY_SSD1306_ERR_STATE      -5  /* not opened */

/*
 * One transport write == one complete bus transaction (I2C START, address,
 * bytes, STOP). Return 0 on success, non-zero on failure. The transport must
 * bound its own wait time; the driver never retries.
 */
typedef struct tinySsd1306Transport {
    int  (*write)(void* ctx, const uint8_t* bytes, size_t len);
    void* ctx;
} tinySsd1306Transport;

typedef struct tinySsd1306Config {
    int width;            /* 128 */
    int height;           /* 64 or 32 */
    int threshold;        /* 1..255, see monochrome policy */
    int rotate180;        /* 0: SEG remap + COM reverse (0xA1, 0xC8) = usual upright module
                             1: (0xA0, 0xC0) = panel mounted upside down */
    uint8_t contrast;     /* 0x00..0xFF, 0x7F is a sane default */
} tinySsd1306Config;

/*
 * Driver state. Caller-owned (static storage recommended on MCUs); the driver
 * never allocates. Holds the reusable transmit buffer:
 * 1 control byte + TINY_SSD1306_FRAME_BYTES.
 */
typedef struct tinySsd1306 {
    tinySsd1306Config cfg;
    tinySsd1306Transport transport;
    int opened;
    int last_transport_code;     /* raw non-zero value from transport.write */
    uint8_t tx[1 + TINY_SSD1306_FRAME_BYTES];
} tinySsd1306;

/* Fills cfg with 128x64, threshold 128, rotate180 0, contrast 0x7F. */
void tinySsd1306DefaultConfig(tinySsd1306Config* cfg);

/* Returns TINY_SSD1306_OK if cfg describes a supported panel. */
int tinySsd1306ValidateConfig(const tinySsd1306Config* cfg);

/* Validates and stores cfg + transport. Sends nothing. */
int tinySsd1306Setup(tinySsd1306* dev, const tinySsd1306Config* cfg, const tinySsd1306Transport* transport);

/* Monochrome decision for one RGB565 pixel (1 = lit). */
int tinySsd1306PixelOn(uint16_t rgb565, int threshold);

/*
 * Packs a width x height RGB565 frame (row-major, stride == width pixels)
 * into GDDRAM page layout. out_len must be >= width * height / 8.
 * Rejects geometry other than the configured one.
 */
int tinySsd1306Pack(const tinySsd1306Config* cfg, const uint16_t* rgb565, int width, int height,
                    uint8_t* out, size_t out_len);

/* Sends the power-up/initialisation command sequence and blanks GDDRAM. */
int tinySsd1306Open(tinySsd1306* dev);

/* Converts and sends one full frame (column/page window + one data write). */
int tinySsd1306PresentRGB565(tinySsd1306* dev, const uint16_t* rgb565, int width, int height);

/* Sends DISPLAY OFF (best effort) and marks the device closed. */
int tinySsd1306Close(tinySsd1306* dev);

/*
 * tinyDisplayDriverOps for the display backend; ctx must be a tinySsd1306*
 * that was set up with tinySsd1306Setup. open() validates width/height
 * against the configuration.
 */
const tinyDisplayDriverOps* tinySsd1306DriverOps(void);

#ifdef __cplusplus
}
#endif
