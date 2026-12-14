/*
 * Portable SSD1306 driver: RGB565 -> 1bpp conversion, GDDRAM packing and the
 * command/data byte stream. No SDK dependency; bytes go out through
 * tinySsd1306Transport. See ssd1306.h for the exact policies.
 */
#include "ssd1306.h"
#include <string.h>

/* Fundamental / addressing / hardware configuration commands (datasheet ch. 9) */
#define CMD_DISPLAY_OFF        0xAE
#define CMD_DISPLAY_ON         0xAF
#define CMD_SET_CLOCK_DIV      0xD5
#define CMD_SET_MULTIPLEX      0xA8
#define CMD_SET_DISPLAY_OFFSET 0xD3
#define CMD_SET_START_LINE     0x40
#define CMD_CHARGE_PUMP        0x8D
#define CMD_MEMORY_MODE        0x20
#define CMD_SEG_REMAP_0        0xA0
#define CMD_SEG_REMAP_127      0xA1
#define CMD_COM_SCAN_INC       0xC0
#define CMD_COM_SCAN_DEC       0xC8
#define CMD_SET_COM_PINS       0xDA
#define CMD_SET_CONTRAST       0x81
#define CMD_SET_PRECHARGE      0xD9
#define CMD_SET_VCOM_DETECT    0xDB
#define CMD_RESUME_RAM         0xA4
#define CMD_NORMAL_DISPLAY     0xA6
#define CMD_DEACTIVATE_SCROLL  0x2E
#define CMD_COLUMN_ADDR        0x21
#define CMD_PAGE_ADDR          0x22

void tinySsd1306DefaultConfig(tinySsd1306Config* cfg) {
    if (!cfg) return;
    cfg->width = 128;
    cfg->height = 64;
    cfg->threshold = 128;
    cfg->rotate180 = 0;
    cfg->contrast = 0x7F;
}

int tinySsd1306ValidateConfig(const tinySsd1306Config* cfg) {
    if (!cfg) return TINY_SSD1306_ERR_ARG;
    if (cfg->width != 128) return TINY_SSD1306_ERR_CONFIG;
    if (cfg->height != 64 && cfg->height != 32) return TINY_SSD1306_ERR_CONFIG;
    if (cfg->threshold < 1 || cfg->threshold > 255) return TINY_SSD1306_ERR_CONFIG;
    if (cfg->rotate180 != 0 && cfg->rotate180 != 1) return TINY_SSD1306_ERR_CONFIG;
    return TINY_SSD1306_OK;
}

int tinySsd1306Setup(tinySsd1306* dev, const tinySsd1306Config* cfg, const tinySsd1306Transport* transport) {
    if (!dev || !cfg || !transport) return TINY_SSD1306_ERR_ARG;
    int rc = tinySsd1306ValidateConfig(cfg);
    if (rc != TINY_SSD1306_OK) return rc;
    if (!transport->write) return TINY_SSD1306_ERR_CONFIG;
    memset(dev, 0, sizeof(*dev));
    dev->cfg = *cfg;
    dev->transport = *transport;
    return TINY_SSD1306_OK;
}

int tinySsd1306PixelOn(uint16_t c, int threshold) {
    unsigned r5 = (c >> 11) & 0x1Fu, g6 = (c >> 5) & 0x3Fu, b5 = c & 0x1Fu;
    unsigned r8 = (r5 << 3) | (r5 >> 2);
    unsigned g8 = (g6 << 2) | (g6 >> 4);
    unsigned b8 = (b5 << 3) | (b5 >> 2);
    unsigned luma = (77u * r8 + 150u * g8 + 29u * b8 + 128u) >> 8;
    return (int)luma >= threshold;
}

/* Source is either a plain uint16_t array or a tinyGraphics frameBuffer. */
typedef struct {
    const uint16_t* raw;
    const pixelBuffer* fb;
} PixelSource;

static inline uint16_t src_get(const PixelSource* s, size_t i) {
    return s->raw ? s->raw[i] : s->fb[i].color.literal;
}

static int pack_source(const tinySsd1306Config* cfg, const PixelSource* src, int width, int height,
                       uint8_t* out, size_t out_len) {
    if (!cfg || !out || (!src->raw && !src->fb)) return TINY_SSD1306_ERR_ARG;
    if (tinySsd1306ValidateConfig(cfg) != TINY_SSD1306_OK) return TINY_SSD1306_ERR_CONFIG;
    if (width != cfg->width || height != cfg->height) return TINY_SSD1306_ERR_SIZE;
    const int pages = height / 8;
    const size_t need = (size_t)width * (size_t)pages;
    if (out_len < need) return TINY_SSD1306_ERR_SIZE;

    for (int p = 0; p < pages; p++) {
        uint8_t* row = out + (size_t)p * (size_t)width;
        for (int x = 0; x < width; x++) {
            uint8_t byte = 0;
            for (int b = 0; b < 8; b++) {
                size_t idx = (size_t)(p * 8 + b) * (size_t)width + (size_t)x;
                if (tinySsd1306PixelOn(src_get(src, idx), cfg->threshold)) {
                    byte |= (uint8_t)(1u << b);
                }
            }
            row[x] = byte;
        }
    }
    return TINY_SSD1306_OK;
}

int tinySsd1306Pack(const tinySsd1306Config* cfg, const uint16_t* rgb565, int width, int height,
                    uint8_t* out, size_t out_len) {
    if (!rgb565) return TINY_SSD1306_ERR_ARG;
    PixelSource src = { rgb565, NULL };
    return pack_source(cfg, &src, width, height, out, out_len);
}

static int send(tinySsd1306* dev, const uint8_t* bytes, size_t len) {
    int rc = dev->transport.write(dev->transport.ctx, bytes, len);
    if (rc != 0) {
        dev->last_transport_code = rc;
        return TINY_SSD1306_ERR_TRANSPORT;
    }
    return TINY_SSD1306_OK;
}

/* Sets the full-screen column/page window, then streams the packed frame
 * already sitting in dev->tx[1..]. */
static int send_frame(tinySsd1306* dev) {
    const int pages = dev->cfg.height / 8;
    const uint8_t window[] = {
        TINY_SSD1306_CTRL_CMD,
        CMD_COLUMN_ADDR, 0x00, (uint8_t)(dev->cfg.width - 1),
        CMD_PAGE_ADDR,   0x00, (uint8_t)(pages - 1),
    };
    int rc = send(dev, window, sizeof(window));
    if (rc != TINY_SSD1306_OK) return rc;
    dev->tx[0] = TINY_SSD1306_CTRL_DATA;
    return send(dev, dev->tx, 1 + (size_t)dev->cfg.width * (size_t)pages);
}

int tinySsd1306Open(tinySsd1306* dev) {
    if (!dev) return TINY_SSD1306_ERR_ARG;
    if (tinySsd1306ValidateConfig(&dev->cfg) != TINY_SSD1306_OK || !dev->transport.write) {
        return TINY_SSD1306_ERR_CONFIG;
    }
    const tinySsd1306Config* c = &dev->cfg;
    const uint8_t init[] = {
        TINY_SSD1306_CTRL_CMD,
        CMD_DISPLAY_OFF,
        CMD_SET_CLOCK_DIV, 0x80,
        CMD_SET_MULTIPLEX, (uint8_t)(c->height - 1),
        CMD_SET_DISPLAY_OFFSET, 0x00,
        CMD_SET_START_LINE | 0x00,
        CMD_CHARGE_PUMP, 0x14,                 /* internal DC-DC (typical modules) */
        CMD_MEMORY_MODE, 0x00,                 /* horizontal addressing */
        c->rotate180 ? CMD_SEG_REMAP_0 : CMD_SEG_REMAP_127,
        c->rotate180 ? CMD_COM_SCAN_INC : CMD_COM_SCAN_DEC,
        CMD_SET_COM_PINS, (uint8_t)(c->height == 64 ? 0x12 : 0x02),
        CMD_SET_CONTRAST, c->contrast,
        CMD_SET_PRECHARGE, 0xF1,
        CMD_SET_VCOM_DETECT, 0x40,
        CMD_RESUME_RAM,
        CMD_NORMAL_DISPLAY,
        CMD_DEACTIVATE_SCROLL,
    };
    dev->opened = 0;
    int rc = send(dev, init, sizeof(init));
    if (rc != TINY_SSD1306_OK) return rc;

    /* Blank GDDRAM (it powers up with random content), then switch on. */
    memset(dev->tx, 0, sizeof(dev->tx));
    rc = send_frame(dev);
    if (rc != TINY_SSD1306_OK) return rc;

    const uint8_t on[] = { TINY_SSD1306_CTRL_CMD, CMD_DISPLAY_ON };
    rc = send(dev, on, sizeof(on));
    if (rc != TINY_SSD1306_OK) return rc;
    dev->opened = 1;
    return TINY_SSD1306_OK;
}

static int present_source(tinySsd1306* dev, const PixelSource* src, int width, int height) {
    if (!dev) return TINY_SSD1306_ERR_ARG;
    if (!dev->opened) return TINY_SSD1306_ERR_STATE;
    int rc = pack_source(&dev->cfg, src, width, height, dev->tx + 1, sizeof(dev->tx) - 1);
    if (rc != TINY_SSD1306_OK) return rc;
    return send_frame(dev);
}

int tinySsd1306PresentRGB565(tinySsd1306* dev, const uint16_t* rgb565, int width, int height) {
    if (!rgb565) return TINY_SSD1306_ERR_ARG;
    PixelSource src = { rgb565, NULL };
    return present_source(dev, &src, width, height);
}

int tinySsd1306Close(tinySsd1306* dev) {
    if (!dev) return TINY_SSD1306_ERR_ARG;
    if (!dev->opened) return TINY_SSD1306_ERR_STATE;
    dev->opened = 0;
    const uint8_t off[] = { TINY_SSD1306_CTRL_CMD, CMD_DISPLAY_OFF };
    return send(dev, off, sizeof(off));
}

/* ---- tinyDisplayDriverOps adapter ------------------------------------- */

static int ssd1306_ops_open(void* ctx, int width, int height) {
    tinySsd1306* dev = (tinySsd1306*)ctx;
    if (!dev) return TINY_SSD1306_ERR_ARG;
    if (width != dev->cfg.width || height != dev->cfg.height) return TINY_SSD1306_ERR_SIZE;
    return tinySsd1306Open(dev);
}

static int ssd1306_ops_present(void* ctx, const frameBuffer* fb) {
    if (!fb || !fb->buffer) return TINY_SSD1306_ERR_ARG;
    PixelSource src = { NULL, fb->buffer };
    return present_source((tinySsd1306*)ctx, &src, fb->width, fb->height);
}

static void ssd1306_ops_close(void* ctx) {
    tinySsd1306* dev = (tinySsd1306*)ctx;
    if (dev && dev->opened) {
        (void)tinySsd1306Close(dev); /* best effort; nothing useful to do on failure */
    }
}

static const tinyDisplayDriverOps g_ssd1306_ops = {
    .name = "SSD1306",
    .open = ssd1306_ops_open,
    .present = ssd1306_ops_present,
    .close = ssd1306_ops_close,
};

const tinyDisplayDriverOps* tinySsd1306DriverOps(void) {
    return &g_ssd1306_ops;
}
