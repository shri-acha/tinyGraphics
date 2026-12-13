/*
 * tinyGraphics on a classic ESP32 with an I2C SSD1306 OLED.
 *
 * Everything on screen is drawn by the normal tinyGraphics renderer into an
 * RGB565 frameBuffer and shown with tinyWindowPresent(), exactly like the
 * desktop and WebAssembly demos. The only ESP32-specific pieces are the I2C
 * transport (ports/esp-idf) and this file.
 *
 * Wiring/address/size come from menuconfig ("tinyGraphics SSD1306 example").
 * The defaults (SDA=21, SCL=22, 0x3C, 128x64) are common-module assumptions.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "sdkconfig.h"

#include "graphics.h"
#include "display_backend.h"
#include "ssd1306.h"
#include "tiny_esp32_i2c.h"

#define OLED_W 128
#define OLED_H CONFIG_TINY_OLED_HEIGHT

static const char* TAG = "tiny_oled";

/* Large/long-lived state lives in static storage, not on the task stack. */
static tinySsd1306 s_oled;      /* includes the 1025-byte transmit buffer */
static tinyEsp32I2c s_i2c;

static void log_heap(const char* when) {
    ESP_LOGI(TAG, "heap %s: free=%u min_free=%u largest_block=%u", when,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
}

static void draw_frame(renderContext* rc, int frame) {
    const Color white = { 0xFFFF };
    const float t = (float)frame * 0.06f;

    /* Screen-space shapes: origin at the top-left corner. */
    rc->origin = (Index){ 0, 0, 0 };
    rc->render_mode = WIREFRAME;
    renderLine2D(rc, (Point2){ 0, 0 }, (Point2){ OLED_W - 1, 0 }, white);
    renderLine2D(rc, (Point2){ OLED_W - 1, 0 }, (Point2){ OLED_W - 1, OLED_H - 1 }, white);
    renderLine2D(rc, (Point2){ OLED_W - 1, OLED_H - 1 }, (Point2){ 0, OLED_H - 1 }, white);
    renderLine2D(rc, (Point2){ 0, OLED_H - 1 }, (Point2){ 0, 0 }, white);

    /* A filled ball bouncing left/right. */
    rc->render_mode = FILLED;
    int r = OLED_H / 6;
    int span = OLED_W / 2 - 2 * r - 4;
    int bx = 2 + r + (int)((float)span * (0.5f + 0.5f * sinf(t * 1.3f)));
    renderCircle2D(rc, (Point2){ bx, OLED_H / 2 }, r, white);

    /* A wireframe triangle spinning about the centre of the right half. */
    rc->origin = (Index){ (3 * OLED_W) / 4, OLED_H / 2, 0 };
    rc->render_mode = WIREFRAME;
    int s = OLED_H / 2 - 4;
    Point2 a = { 0, -s }, b = { (s * 87) / 100, s / 2 }, c = { -(s * 87) / 100, s / 2 };
    Point2* tri[3] = { &a, &b, &c };
    renderAngledTriangle2D(rc, tri, t, Z, white);
}

static void render_task(void* arg) {
    (void)arg;
    log_heap("before tinyGraphics");
    ESP_LOGI(TAG, "sizeof: renderContext=%u tinySsd1306=%u pixel=%u depth=%u",
             (unsigned)sizeof(renderContext), (unsigned)sizeof(tinySsd1306),
             (unsigned)sizeof(pixelBuffer), (unsigned)sizeof(int));

    renderContext* rc = NULL;
    tinyWindow* win = NULL;
    int i2c_open = 0;

    /* 1. renderer state: RGB565 colour + int depth buffers on the heap */
    rc = (renderContext*)calloc(1, sizeof(renderContext));
    if (!rc) { ESP_LOGE(TAG, "renderContext allocation failed"); goto out; }
    rc->frame_buffer = createFrameBuffer(OLED_W, OLED_H);
    if (!rc->frame_buffer) {
        ESP_LOGE(TAG, "frameBuffer allocation failed (%dx%d needs %u bytes)",
                 OLED_W, OLED_H, (unsigned)(OLED_W * OLED_H * (sizeof(pixelBuffer) + sizeof(int))));
        goto out;
    }
    rc->scene_context = newSceneContext();
    if (!rc->scene_context) {
        ESP_LOGE(TAG, "sceneContext allocation failed (%u bytes)", (unsigned)sizeof(sceneContext));
        goto out;   /* destroyContext frees the frameBuffer; scene_context is NULL */
    }
    initEventContext(rc);
    log_heap("after frameBuffer");

    /* 2. I2C bus + device (no probing; the first write is the init sequence) */
    tinyEsp32I2cConfig i2c_cfg = {
        .i2c_port = CONFIG_TINY_OLED_I2C_PORT,
        .sda_gpio = CONFIG_TINY_OLED_SDA_GPIO,
        .scl_gpio = CONFIG_TINY_OLED_SCL_GPIO,
        .address = CONFIG_TINY_OLED_ADDRESS,
        .scl_hz = CONFIG_TINY_OLED_I2C_HZ,
        .timeout_ms = CONFIG_TINY_OLED_I2C_TIMEOUT_MS,
#ifdef CONFIG_TINY_OLED_INTERNAL_PULLUPS
        .internal_pullups = true,
#else
        .internal_pullups = false,
#endif
    };
    tinySsd1306Transport transport;
    esp_err_t err = tinyEsp32I2cOpen(&s_i2c, &i2c_cfg, &transport);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C setup failed (port %d SDA %d SCL %d addr 0x%02X %d Hz): %s",
                 i2c_cfg.i2c_port, i2c_cfg.sda_gpio, i2c_cfg.scl_gpio, i2c_cfg.address,
                 (int)i2c_cfg.scl_hz, esp_err_to_name(err));
        goto out;
    }
    i2c_open = 1;

    /* 3. SSD1306 driver state (caller-owned, never allocates) */
    tinySsd1306Config oled_cfg;
    tinySsd1306DefaultConfig(&oled_cfg);
    oled_cfg.height = OLED_H;
    oled_cfg.threshold = CONFIG_TINY_OLED_THRESHOLD;
    oled_cfg.contrast = (uint8_t)CONFIG_TINY_OLED_CONTRAST;
#ifdef CONFIG_TINY_OLED_ROTATE180
    oled_cfg.rotate180 = 1;
#endif
    int rc_ssd = tinySsd1306Setup(&s_oled, &oled_cfg, &transport);
    if (rc_ssd != TINY_SSD1306_OK) {
        ESP_LOGE(TAG, "unsupported SSD1306 configuration (%d)", rc_ssd);
        goto out;
    }

    /* 4. the ordinary tinyWindow API with the display backend */
    tinyDisplayDriver drv = {
        .ops = tinySsd1306DriverOps(), .ctx = &s_oled, .width = OLED_W, .height = OLED_H,
    };
    win = tinyCreateWindow(tinyGetDisplayBackend(), OLED_W, OLED_H, "oled", rc, &drv);
    if (!win) {
        ESP_LOGE(TAG, "display init failed: %s (driver code %d, last I2C error %s)",
                 tinyDisplayErrorString(drv.init_error), drv.init_driver_code,
                 esp_err_to_name(s_i2c.last_err));
        goto out;
    }
    ESP_LOGI(TAG, "SSD1306 %dx%d at 0x%02X up; threshold %d", OLED_W, OLED_H,
             CONFIG_TINY_OLED_ADDRESS, CONFIG_TINY_OLED_THRESHOLD);
    log_heap("after display open");

    /* 5. frame loop: draw, present (synchronous I2C transfer), yield */
    TickType_t last_wake = xTaskGetTickCount();
    const TickType_t period = pdMS_TO_TICKS(CONFIG_TINY_OLED_FRAME_MS) ? pdMS_TO_TICKS(CONFIG_TINY_OLED_FRAME_MS) : 1;
    int64_t window_start = esp_timer_get_time();
    for (int frame = 0; !tinyWindowShouldClose(win); frame++) {
        draw_frame(rc, frame);
        tinyWindowPresent(win);

        if (frame > 0 && frame % 250 == 0) {
            int64_t now = esp_timer_get_time();
            ESP_LOGI(TAG, "frames=%lu fps=%.1f stack_free=%u",
                     tinyDisplayBackendFrameCount(win),
                     250.0 * 1e6 / (double)(now - window_start),
                     (unsigned)uxTaskGetStackHighWaterMark(NULL));
            log_heap("running");
            window_start = now;
        }
        xTaskDelayUntil(&last_wake, period);   /* always yields */
    }

    int driver_code = 0;
    int derr = tinyDisplayBackendGetError(win, &driver_code);
    ESP_LOGE(TAG, "display stopped after %lu frames: %s (driver code %d, last I2C error %s)",
             tinyDisplayBackendFrameCount(win), tinyDisplayErrorString(derr), driver_code,
             esp_err_to_name(s_i2c.last_err));

out:
    if (win) tinyDestroyWindow(win);    /* SSD1306 DISPLAY OFF, best effort */
    if (i2c_open) tinyEsp32I2cClose(&s_i2c);
    if (rc) destroyContext(rc);         /* frees frameBuffer + sceneContext */
    log_heap("after cleanup");
    vTaskDelete(NULL);
}

void app_main(void) {
    BaseType_t ok = xTaskCreate(render_task, "tiny_render", CONFIG_TINY_OLED_TASK_STACK, NULL,
                                tskIDLE_PRIORITY + 1, NULL);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "could not create render task (stack %d bytes)", CONFIG_TINY_OLED_TASK_STACK);
    }
}
