#pragma once
/*
 * ESP-IDF I2C transport for the portable SSD1306 driver (ESP-IDF >= 5.2
 * "i2c_master" driver; built and linked against ESP-IDF v5.5.6).
 *
 * This is the only file in tinyGraphics that touches the SDK. It turns a
 * tinySsd1306Transport.write() into one i2c_master_transmit() with a bounded
 * timeout. No probing, no retries.
 */
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"
#include "ssd1306.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int i2c_port;          /* 0 .. I2C_NUM_MAX-1 (0 or 1 on classic ESP32) */
    int sda_gpio;          /* must be output-capable (not GPIO34..39) */
    int scl_gpio;
    uint16_t address;      /* 7-bit, 0x08..0x77 (SSD1306: 0x3C or 0x3D) */
    uint32_t scl_hz;       /* 10 kHz .. 400 kHz (SSD1306 fast-mode limit) */
    int timeout_ms;        /* per transaction, 1..1000 */
    bool internal_pullups; /* weak (~45k) pull-ups; real boards want external 4.7k */
} tinyEsp32I2cConfig;

/* Caller-owned transport state (static storage recommended). */
typedef struct {
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t dev;
    int timeout_ms;
    esp_err_t last_err;    /* last non-ESP_OK result of a transmit */
} tinyEsp32I2c;

/*
 * Validates cfg, creates the bus and device and fills *out so it can be
 * passed to tinySsd1306Setup(). Returns ESP_ERR_INVALID_ARG for unsupported
 * configuration. On any failure everything acquired is released and t is
 * left closed. Does not talk to the device.
 */
esp_err_t tinyEsp32I2cOpen(tinyEsp32I2c* t, const tinyEsp32I2cConfig* cfg, tinySsd1306Transport* out);

/* Removes the device and deletes the bus. Safe to call twice / after a failed open. */
void tinyEsp32I2cClose(tinyEsp32I2c* t);

#ifdef __cplusplus
}
#endif
