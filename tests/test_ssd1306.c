/* SSD1306 conversion, packing and byte stream, via a fake transport. */
#include "tiny_test.h"
#include "fixtures.h"
#include <string.h>

static uint16_t g_px[128 * 64];
static uint8_t g_out[1024];
static FakeTransport g_ft;
static tinySsd1306 g_dev;
static CaptureDriver g_cap;

static const uint8_t k_init_128x64[] = {
    0x00, 0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14, 0x20, 0x00,
    0xA1, 0xC8, 0xDA, 0x12, 0x81, 0x7F, 0xD9, 0xF1, 0xDB, 0x40, 0xA4, 0xA6, 0x2E,
};
static const uint8_t k_window_128x64[] = { 0x00, 0x21, 0x00, 0x7F, 0x22, 0x00, 0x07 };

static int bytes_eq(const FakeTransport* ft, int i, const uint8_t* exp, size_t n) {
    return ft->len[i] == n && memcmp(fake_bytes(ft, i), exp, n) == 0;
}

static void setup_default(int fail_at) {
    memset(&g_ft, 0, sizeof(g_ft));
    g_ft.fail_at = fail_at;
    tinySsd1306Config cfg;
    tinySsd1306DefaultConfig(&cfg);
    tinySsd1306Transport t = fake_transport(&g_ft);
    CHECK_EQ_INT(tinySsd1306Setup(&g_dev, &cfg, &t), TINY_SSD1306_OK);
}

static void test_pixel_threshold(void) {
    /* luma values: red 77, green 149, blue 29, white 255 */
    CHECK_EQ_INT(tinySsd1306PixelOn(0x0000, 1), 0);
    CHECK_EQ_INT(tinySsd1306PixelOn(0xFFFF, 255), 1);
    CHECK_EQ_INT(tinySsd1306PixelOn(RGB565_RED, 77), 1);
    CHECK_EQ_INT(tinySsd1306PixelOn(RGB565_RED, 78), 0);
    CHECK_EQ_INT(tinySsd1306PixelOn(RGB565_GREEN, 149), 1);
    CHECK_EQ_INT(tinySsd1306PixelOn(RGB565_GREEN, 150), 0);
    CHECK_EQ_INT(tinySsd1306PixelOn(RGB565_BLUE, 29), 1);
    CHECK_EQ_INT(tinySsd1306PixelOn(RGB565_BLUE, 30), 0);
    CHECK_EQ_INT(tinySsd1306PixelOn(0x0841, 1), 1);   /* darkest non-black grey: luma 8 */
    CHECK_EQ_INT(tinySsd1306PixelOn(0x0841, 9), 0);
}

static void test_pack_corners_and_pages(void) {
    tinySsd1306Config cfg; tinySsd1306DefaultConfig(&cfg);
    memset(g_px, 0, sizeof(g_px));
    g_px[0 * 128 + 0]    = RGB565_WHITE;   /* (0,0)   -> byte 0,   bit 0 */
    g_px[0 * 128 + 127]  = RGB565_WHITE;   /* (127,0) -> byte 127, bit 0 */
    g_px[7 * 128 + 1]    = RGB565_WHITE;   /* (1,7)   -> byte 1,   bit 7 */
    g_px[8 * 128 + 1]    = RGB565_WHITE;   /* (1,8)   -> byte 129, bit 0 */
    g_px[63 * 128 + 0]   = RGB565_WHITE;   /* (0,63)  -> byte 896, bit 7 */
    g_px[63 * 128 + 127] = RGB565_WHITE;   /* (127,63)-> byte 1023,bit 7 */
    g_px[20 * 128 + 5]   = RGB565_BLUE;    /* below default threshold 128 */
    memset(g_out, 0xAA, sizeof(g_out));
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 64, g_out, sizeof(g_out)), TINY_SSD1306_OK);
    CHECK_EQ_INT(g_out[0], 0x01);
    CHECK_EQ_INT(g_out[127], 0x01);
    CHECK_EQ_INT(g_out[1], 0x80);
    CHECK_EQ_INT(g_out[129], 0x01);
    CHECK_EQ_INT(g_out[896], 0x80);
    CHECK_EQ_INT(g_out[1023], 0x80);
    int nonzero = 0;
    for (int i = 0; i < 1024; i++) nonzero += g_out[i] != 0;
    CHECK_EQ_INT(nonzero, 6);

    /* all black / all white */
    memset(g_px, 0, sizeof(g_px));
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 64, g_out, sizeof(g_out)), TINY_SSD1306_OK);
    int any = 0; for (int i = 0; i < 1024; i++) any |= g_out[i];
    CHECK_EQ_INT(any, 0);
    for (int i = 0; i < 128 * 64; i++) g_px[i] = RGB565_WHITE;
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 64, g_out, sizeof(g_out)), TINY_SSD1306_OK);
    int all = 0xFF; for (int i = 0; i < 1024; i++) all &= g_out[i];
    CHECK_EQ_INT(all, 0xFF);

    /* threshold changes the decision for the same frame */
    for (int i = 0; i < 128 * 64; i++) g_px[i] = RGB565_RED;
    cfg.threshold = 77;
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 64, g_out, sizeof(g_out)), TINY_SSD1306_OK);
    CHECK_EQ_INT(g_out[500], 0xFF);
    cfg.threshold = 78;
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 64, g_out, sizeof(g_out)), TINY_SSD1306_OK);
    CHECK_EQ_INT(g_out[500], 0x00);
}

static void test_pack_128x32(void) {
    tinySsd1306Config cfg; tinySsd1306DefaultConfig(&cfg);
    cfg.height = 32;
    memset(g_px, 0, sizeof(g_px));
    g_px[31 * 128 + 127] = RGB565_WHITE;
    memset(g_out, 0xAA, sizeof(g_out));
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 32, g_out, 512), TINY_SSD1306_OK);
    CHECK_EQ_INT(g_out[511], 0x80);
    CHECK_EQ_INT(g_out[512], 0xAA);   /* nothing written past the 512-byte frame */
}

static void test_invalid_config_and_sizes(void) {
    tinySsd1306Config cfg; tinySsd1306DefaultConfig(&cfg);
    CHECK_EQ_INT(tinySsd1306ValidateConfig(&cfg), TINY_SSD1306_OK);
    CHECK_EQ_INT(tinySsd1306ValidateConfig(NULL), TINY_SSD1306_ERR_ARG);
    tinySsd1306Config bad;
    bad = cfg; bad.width = 64;       CHECK_EQ_INT(tinySsd1306ValidateConfig(&bad), TINY_SSD1306_ERR_CONFIG);
    bad = cfg; bad.width = 0;        CHECK_EQ_INT(tinySsd1306ValidateConfig(&bad), TINY_SSD1306_ERR_CONFIG);
    bad = cfg; bad.height = 48;      CHECK_EQ_INT(tinySsd1306ValidateConfig(&bad), TINY_SSD1306_ERR_CONFIG);
    bad = cfg; bad.height = 128;     CHECK_EQ_INT(tinySsd1306ValidateConfig(&bad), TINY_SSD1306_ERR_CONFIG);
    bad = cfg; bad.threshold = 0;    CHECK_EQ_INT(tinySsd1306ValidateConfig(&bad), TINY_SSD1306_ERR_CONFIG);
    bad = cfg; bad.threshold = 256;  CHECK_EQ_INT(tinySsd1306ValidateConfig(&bad), TINY_SSD1306_ERR_CONFIG);
    bad = cfg; bad.rotate180 = 2;    CHECK_EQ_INT(tinySsd1306ValidateConfig(&bad), TINY_SSD1306_ERR_CONFIG);

    FakeTransport ft; memset(&ft, 0, sizeof(ft));
    tinySsd1306Transport t = fake_transport(&ft);
    tinySsd1306Transport no_write = { NULL, NULL };
    bad = cfg; bad.height = 48;
    CHECK_EQ_INT(tinySsd1306Setup(&g_dev, &bad, &t), TINY_SSD1306_ERR_CONFIG);
    CHECK_EQ_INT(tinySsd1306Setup(&g_dev, &cfg, &no_write), TINY_SSD1306_ERR_CONFIG);
    CHECK_EQ_INT(tinySsd1306Setup(NULL, &cfg, &t), TINY_SSD1306_ERR_ARG);
    CHECK_EQ_INT(tinySsd1306Setup(&g_dev, &cfg, NULL), TINY_SSD1306_ERR_ARG);

    /* mismatched frame geometry and short output buffer */
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 32, g_out, sizeof(g_out)), TINY_SSD1306_ERR_SIZE);
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 64, 64, g_out, sizeof(g_out)), TINY_SSD1306_ERR_SIZE);
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 64, g_out, 1023), TINY_SSD1306_ERR_SIZE);
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, NULL, 128, 64, g_out, 1024), TINY_SSD1306_ERR_ARG);
    CHECK_EQ_INT(tinySsd1306Pack(&cfg, g_px, 128, 64, NULL, 1024), TINY_SSD1306_ERR_ARG);

    /* present before open; nothing sent */
    CHECK_EQ_INT(tinySsd1306Setup(&g_dev, &cfg, &t), TINY_SSD1306_OK);
    CHECK_EQ_INT(tinySsd1306PresentRGB565(&g_dev, g_px, 128, 64), TINY_SSD1306_ERR_STATE);
    CHECK_EQ_INT(tinySsd1306Close(&g_dev), TINY_SSD1306_ERR_STATE);
    CHECK_EQ_INT(ft.writes, 0);
}

static void test_open_present_close_stream(void) {
    setup_default(0);
    CHECK_EQ_INT(tinySsd1306Open(&g_dev), TINY_SSD1306_OK);
    CHECK_EQ_INT(g_ft.writes, 4);
    CHECK(bytes_eq(&g_ft, 0, k_init_128x64, sizeof(k_init_128x64)));
    CHECK(bytes_eq(&g_ft, 1, k_window_128x64, sizeof(k_window_128x64)));
    CHECK_EQ_INT(g_ft.len[2], 1025);
    CHECK_EQ_INT(fake_bytes(&g_ft, 2)[0], 0x40);
    int any = 0; for (int i = 1; i < 1025; i++) any |= fake_bytes(&g_ft, 2)[i];
    CHECK_EQ_INT(any, 0);                                   /* GDDRAM blanked */
    const uint8_t on[] = { 0x00, 0xAF };
    CHECK(bytes_eq(&g_ft, 3, on, 2));

    memset(g_px, 0, sizeof(g_px));
    g_px[8 * 128 + 3] = RGB565_WHITE;
    CHECK_EQ_INT(tinySsd1306PresentRGB565(&g_dev, g_px, 128, 64), TINY_SSD1306_OK);
    CHECK_EQ_INT(g_ft.writes, 6);
    CHECK(bytes_eq(&g_ft, 4, k_window_128x64, sizeof(k_window_128x64)));
    CHECK_EQ_INT(g_ft.len[5], 1025);
    CHECK_EQ_INT(fake_bytes(&g_ft, 5)[0], 0x40);
    CHECK_EQ_INT(fake_bytes(&g_ft, 5)[1 + 128 + 3], 0x01);

    /* repeated frames reuse the same buffer and produce identical streams */
    CHECK_EQ_INT(tinySsd1306PresentRGB565(&g_dev, g_px, 128, 64), TINY_SSD1306_OK);
    CHECK_EQ_INT(g_ft.writes, 8);
    CHECK(memcmp(fake_bytes(&g_ft, 5), fake_bytes(&g_ft, 7), 1025) == 0);

    CHECK_EQ_INT(tinySsd1306Close(&g_dev), TINY_SSD1306_OK);
    const uint8_t off[] = { 0x00, 0xAE };
    CHECK(bytes_eq(&g_ft, 8, off, 2));
    CHECK_EQ_INT(tinySsd1306PresentRGB565(&g_dev, g_px, 128, 64), TINY_SSD1306_ERR_STATE);
    CHECK_EQ_INT(g_ft.writes, 9);
}

static void test_rotation_and_128x32_stream(void) {
    memset(&g_ft, 0, sizeof(g_ft));
    tinySsd1306Config cfg; tinySsd1306DefaultConfig(&cfg);
    cfg.height = 32; cfg.rotate180 = 1; cfg.contrast = 0xCF;
    tinySsd1306Transport t = fake_transport(&g_ft);
    CHECK_EQ_INT(tinySsd1306Setup(&g_dev, &cfg, &t), TINY_SSD1306_OK);
    CHECK_EQ_INT(tinySsd1306Open(&g_dev), TINY_SSD1306_OK);
    const uint8_t* init = fake_bytes(&g_ft, 0);
    CHECK_EQ_INT(init[5], 0x1F);      /* multiplex = 31 */
    CHECK_EQ_INT(init[13], 0xA0);     /* no segment remap */
    CHECK_EQ_INT(init[14], 0xC0);     /* COM scan increment */
    CHECK_EQ_INT(init[16], 0x02);     /* sequential COM pins for 32 rows */
    CHECK_EQ_INT(init[18], 0xCF);     /* contrast */
    const uint8_t window[] = { 0x00, 0x21, 0x00, 0x7F, 0x22, 0x00, 0x03 };
    CHECK(bytes_eq(&g_ft, 1, window, sizeof(window)));
    CHECK_EQ_INT(g_ft.len[2], 513);
}

static void test_transport_failures(void) {
    /* failure at each of the 4 open writes: error surfaced, no further writes */
    for (int k = 1; k <= 4; k++) {
        setup_default(k);
        g_ft.fail_code = 100 + k;
        CHECK_EQ_INT(tinySsd1306Open(&g_dev), TINY_SSD1306_ERR_TRANSPORT);
        CHECK_EQ_INT(g_ft.writes, k);
        CHECK_EQ_INT(g_dev.opened, 0);
        CHECK_EQ_INT(g_dev.last_transport_code, 100 + k);
    }
    /* failure in each of the 2 present writes */
    for (int k = 5; k <= 6; k++) {
        setup_default(k);
        CHECK_EQ_INT(tinySsd1306Open(&g_dev), TINY_SSD1306_OK);
        memset(g_px, 0, sizeof(g_px));
        CHECK_EQ_INT(tinySsd1306PresentRGB565(&g_dev, g_px, 128, 64), TINY_SSD1306_ERR_TRANSPORT);
        CHECK_EQ_INT(g_ft.writes, k);
    }
}

/* Both drivers, same backend, same draw code: SSD1306 bytes == pack(capture). */
static void test_two_drivers_same_contract(void) {
    memset(&g_cap, 0, sizeof(g_cap));
    renderContext* rc = make_rc(128, 64);
    tinyDisplayDriver cap_drv = capture_descriptor(&g_cap, 128, 64);
    tinyWindow* w1 = tinyCreateWindow(tinyGetDisplayBackend(), 128, 64, NULL, rc, &cap_drv);
    CHECK(w1 != NULL);
    draw_scene(rc, 3);
    tinyWindowPresent(w1);
    tinyDestroyWindow(w1);

    setup_default(0);
    tinyDisplayDriver ssd_drv = { tinySsd1306DriverOps(), &g_dev, 128, 64, 0, 0 };
    tinyWindow* w2 = tinyCreateWindow(tinyGetDisplayBackend(), 128, 64, NULL, rc, &ssd_drv);
    CHECK(w2 != NULL);
    CHECK_EQ_INT(g_ft.writes, 4);
    draw_scene(rc, 3);
    tinyWindowPresent(w2);
    CHECK_EQ_INT(tinyDisplayBackendGetError(w2, NULL), TINY_DISPLAY_OK);
    CHECK_EQ_INT(g_ft.writes, 6);

    CHECK_EQ_INT(tinySsd1306Pack(&g_dev.cfg, g_cap.last, 128, 64, g_out, sizeof(g_out)), TINY_SSD1306_OK);
    CHECK_EQ_INT(g_ft.len[5], 1025);
    CHECK(memcmp(fake_bytes(&g_ft, 5) + 1, g_out, 1024) == 0);
    int lit = 0; for (int i = 0; i < 1024; i++) lit += g_out[i] != 0;
    CHECK(lit > 50);                                        /* the scene is visible */

    tinyDestroyWindow(w2);
    CHECK_EQ_INT(g_ft.writes, 7);                           /* DISPLAY OFF on destroy */
    const uint8_t off[] = { 0x00, 0xAE };
    CHECK(bytes_eq(&g_ft, 6, off, 2));
    free_rc(rc);
}

static void test_ssd1306_through_backend_failures(void) {
    renderContext* rc = make_rc(128, 64);

    /* open failure surfaces through init_error, no close traffic */
    setup_default(1);
    g_ft.fail_code = 9;
    tinyDisplayDriver drv = { tinySsd1306DriverOps(), &g_dev, 128, 64, 0, 0 };
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 128, 64, NULL, rc, &drv) == NULL);
    CHECK_EQ_INT(drv.init_error, TINY_DISPLAY_ERR_OPEN);
    CHECK_EQ_INT(drv.init_driver_code, TINY_SSD1306_ERR_TRANSPORT);
    CHECK_EQ_INT(g_ft.writes, 1);

    /* configured for 128x32 but window is 128x64 -> rejected before any I/O */
    memset(&g_ft, 0, sizeof(g_ft));
    tinySsd1306Config c32; tinySsd1306DefaultConfig(&c32); c32.height = 32;
    tinySsd1306Transport t = fake_transport(&g_ft);
    CHECK_EQ_INT(tinySsd1306Setup(&g_dev, &c32, &t), TINY_SSD1306_OK);
    drv = (tinyDisplayDriver){ tinySsd1306DriverOps(), &g_dev, 128, 64, 0, 0 };
    CHECK(tinyCreateWindow(tinyGetDisplayBackend(), 128, 64, NULL, rc, &drv) == NULL);
    CHECK_EQ_INT(drv.init_error, TINY_DISPLAY_ERR_OPEN);
    CHECK_EQ_INT(drv.init_driver_code, TINY_SSD1306_ERR_SIZE);
    CHECK_EQ_INT(g_ft.writes, 0);

    /* present failure latches, closes the window, and stops traffic */
    setup_default(6);
    drv = (tinyDisplayDriver){ tinySsd1306DriverOps(), &g_dev, 128, 64, 0, 0 };
    tinyWindow* win = tinyCreateWindow(tinyGetDisplayBackend(), 128, 64, NULL, rc, &drv);
    CHECK(win != NULL);
    draw_scene(rc, 0);
    tinyWindowPresent(win);
    int code = 0;
    CHECK_EQ_INT(tinyDisplayBackendGetError(win, &code), TINY_DISPLAY_ERR_PRESENT);
    CHECK_EQ_INT(code, TINY_SSD1306_ERR_TRANSPORT);
    CHECK_EQ_INT(tinyWindowShouldClose(win), 1);
    tinyWindowPresent(win);
    CHECK_EQ_INT(g_ft.writes, 6);
    tinyDestroyWindow(win);
    CHECK_EQ_INT(g_ft.writes, 7);           /* one best-effort DISPLAY OFF */
    free_rc(rc);
}

void run_ssd1306_tests(void) {
    RUN(test_pixel_threshold);
    RUN(test_pack_corners_and_pages);
    RUN(test_pack_128x32);
    RUN(test_invalid_config_and_sizes);
    RUN(test_open_present_close_stream);
    RUN(test_rotation_and_128x32_stream);
    RUN(test_transport_failures);
    RUN(test_two_drivers_same_contract);
    RUN(test_ssd1306_through_backend_failures);
}
