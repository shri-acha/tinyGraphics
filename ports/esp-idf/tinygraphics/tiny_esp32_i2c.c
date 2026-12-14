#include "tiny_esp32_i2c.h"
#include <string.h>
#include "driver/gpio.h"

static int esp32_i2c_write(void* ctx, const uint8_t* bytes, size_t len) {
    tinyEsp32I2c* t = (tinyEsp32I2c*)ctx;
    if (!t || !t->dev) return (int)ESP_ERR_INVALID_STATE;
    esp_err_t err = i2c_master_transmit(t->dev, bytes, len, t->timeout_ms);
    if (err != ESP_OK) {
        t->last_err = err;
        return (int)err;
    }
    return 0;
}

static bool config_ok(const tinyEsp32I2cConfig* c) {
    if (c->i2c_port < 0 || c->i2c_port >= I2C_NUM_MAX) return false;
    if (!GPIO_IS_VALID_OUTPUT_GPIO(c->sda_gpio) || !GPIO_IS_VALID_OUTPUT_GPIO(c->scl_gpio)) return false;
    if (c->sda_gpio == c->scl_gpio) return false;
    if (c->address < 0x08 || c->address > 0x77) return false;
    if (c->scl_hz < 10000 || c->scl_hz > 400000) return false;
    if (c->timeout_ms < 1 || c->timeout_ms > 1000) return false;
    return true;
}

esp_err_t tinyEsp32I2cOpen(tinyEsp32I2c* t, const tinyEsp32I2cConfig* cfg, tinySsd1306Transport* out) {
    if (!t || !cfg || !out) return ESP_ERR_INVALID_ARG;
    memset(t, 0, sizeof(*t));
    if (!config_ok(cfg)) return ESP_ERR_INVALID_ARG;

    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = cfg->i2c_port,
        .sda_io_num = (gpio_num_t)cfg->sda_gpio,
        .scl_io_num = (gpio_num_t)cfg->scl_gpio,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = cfg->internal_pullups,
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &t->bus);
    if (err != ESP_OK) {
        t->bus = NULL;
        return err;
    }

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = cfg->address,
        .scl_speed_hz = cfg->scl_hz,
    };
    err = i2c_master_bus_add_device(t->bus, &dev_cfg, &t->dev);
    if (err != ESP_OK) {
        t->dev = NULL;
        tinyEsp32I2cClose(t);
        return err;
    }

    t->timeout_ms = cfg->timeout_ms;
    out->write = esp32_i2c_write;
    out->ctx = t;
    return ESP_OK;
}

void tinyEsp32I2cClose(tinyEsp32I2c* t) {
    if (!t) return;
    if (t->dev) {
        (void)i2c_master_bus_rm_device(t->dev);
        t->dev = NULL;
    }
    if (t->bus) {
        (void)i2c_del_master_bus(t->bus);
        t->bus = NULL;
    }
}
