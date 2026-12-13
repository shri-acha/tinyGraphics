#pragma once
#include "../graphics.h"
#include "../display_backend.h"
#include "../src/display/ssd1306.h"

/* ---- capture driver: second tinyDisplayDriver implementation ---------- */
#define CAPTURE_MAX_PIXELS (128 * 64)
typedef struct {
    int open_calls, present_calls, close_calls;
    int open_w, open_h;
    int fail_open;            /* non-zero: open returns this code */
    int fail_present_at;      /* 1-based present call that fails, 0 = never */
    int fail_code;            /* returned by the failing present */
    int last_w, last_h;
    uint16_t last[CAPTURE_MAX_PIXELS];
} CaptureDriver;

const tinyDisplayDriverOps* capture_ops(void);
tinyDisplayDriver capture_descriptor(CaptureDriver* cap, int w, int h);

/* ---- fake SSD1306 transport ------------------------------------------- */
#define FAKE_MAX_WRITES 64
#define FAKE_MAX_BYTES  (16 * 1024)
typedef struct {
    int writes;
    int fail_at;              /* 1-based write that fails, 0 = never */
    int fail_code;
    size_t off[FAKE_MAX_WRITES];
    size_t len[FAKE_MAX_WRITES];
    uint8_t bytes[FAKE_MAX_BYTES];
    size_t used;
} FakeTransport;

int fake_write(void* ctx, const uint8_t* bytes, size_t len);
tinySsd1306Transport fake_transport(FakeTransport* ft);
const uint8_t* fake_bytes(const FakeTransport* ft, int i); /* 0-based write i */

/* ---- render helpers ---------------------------------------------------- */
renderContext* make_rc(int w, int h);   /* FILLED, origin 0, with scene context */
void free_rc(renderContext* rc);
/* Deterministic scene drawn through the public tinyGraphics API only. */
void draw_scene(renderContext* rc, int frame);

#define RGB565_WHITE 0xFFFF
#define RGB565_RED   0xF800
#define RGB565_GREEN 0x07E0
#define RGB565_BLUE  0x001F
