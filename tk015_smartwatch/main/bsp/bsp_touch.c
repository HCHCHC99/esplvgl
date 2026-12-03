/**
 ****************************************************************************************************
 * @file        bsp_touch.c
 * @brief       CST820 I2C 触摸驱动，只依赖 ESP-IDF，不包含 LVGL
 ****************************************************************************************************
 */

#include "config.h"
#include "bsp_touch.h"

#include "driver/i2c.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_ft5x06.h"
#include "esp_check.h"
#include "esp_log.h"

#define TAG "BSP_TOUCH"

static esp_lcd_panel_io_handle_t s_tp_io = NULL;
static esp_lcd_touch_handle_t s_touch = NULL;

static bool bsp_touch_read(uint16_t *x, uint16_t *y, uint16_t *x2, uint16_t *y2, uint8_t *points)
{
    uint16_t xs[2] = {0};
    uint16_t ys[2] = {0};
    uint8_t cnt = 0;

    if (s_touch == NULL || x == NULL || y == NULL || points == NULL)
    {
        return false;
    }

    esp_lcd_touch_read_data(s_touch);

    if (!esp_lcd_touch_get_coordinates(s_touch, xs, ys, NULL, &cnt, 2) || cnt == 0)
    {
        *points = 0;
        return false;
    }

    *x = xs[0];
    *y = ys[0];
    *points = cnt;

    if (cnt >= 2)
    {
        if (x2 != NULL)
        {
            *x2 = xs[1];
        }
        if (y2 != NULL)
        {
            *y2 = ys[1];
        }
    }

    return true;
}

static const bsp_touch_ops_t s_ops = {
    .read = bsp_touch_read,
};

esp_err_t bsp_touch_init(void)
{
    ESP_LOGI(TAG, "初始化 CST820");

    const i2c_config_t i2c_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = TOUCH_I2C_SDA,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_io_num = TOUCH_I2C_SCL,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = TOUCH_I2C_CLK_HZ,
    };

    ESP_RETURN_ON_ERROR(i2c_param_config(TOUCH_I2C_PORT, &i2c_conf),
                        TAG, "i2c_param_config failed");
    ESP_RETURN_ON_ERROR(i2c_driver_install(TOUCH_I2C_PORT, i2c_conf.mode, 0, 0, 0),
                        TAG, "i2c_driver_install failed");

    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = LCD_H_RES,
        .y_max = LCD_V_RES,
        .rst_gpio_num = GPIO_NUM_NC,
        .int_gpio_num = GPIO_NUM_NC,
        .levels = {
            .reset = 0,
            .interrupt = 0,
        },
        .flags = {
            .swap_xy = LCD_SWAP_XY,
            .mirror_x = LCD_MIRROR_X,
            .mirror_y = LCD_MIRROR_Y,
        },
    };

    const esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_FT5x06_CONFIG();
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)TOUCH_I2C_PORT,
                                                 &tp_io_config, &s_tp_io),
                        TAG, "esp_lcd_new_panel_io_i2c failed");

    ESP_RETURN_ON_ERROR(esp_lcd_touch_new_i2c_ft5x06(s_tp_io, &tp_cfg, &s_touch),
                        TAG, "esp_lcd_touch_new_i2c_ft5x06 failed");

    ESP_LOGI(TAG, "CST820 初始化完成");
    return ESP_OK;
}

const bsp_touch_ops_t *bsp_touch_get_ops(void)
{
    return &s_ops;
}
