/**
 ****************************************************************************************************
 * @file        bsp_display.c
 * @brief       QSPI + JD9855 显示驱动，只依赖 ESP-IDF，不包含 LVGL
 ****************************************************************************************************
 */

#include "config.h"
#include "bsp_display.h"

#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_jd9855.h"
#include "esp_check.h"
#include "esp_log.h"

#define TAG "BSP_DISP"

static esp_lcd_panel_io_handle_t s_lcd_io = NULL;
static esp_lcd_panel_handle_t s_lcd_panel = NULL;
static bsp_display_ops_t s_ops = {0};

esp_err_t bsp_display_init(void)
{
    ESP_LOGI(TAG, "初始化 QSPI 总线");

    const spi_bus_config_t buscfg = SPD2010_PANEL_BUS_QSPI_CONFIG(
        LCD_PIN_PCLK,
        LCD_PIN_DATA0,
        LCD_PIN_DATA1,
        LCD_PIN_DATA2,
        LCD_PIN_DATA3,
        LCD_H_RES * LCD_V_RES * LCD_BIT_PER_PIXEL / 8);

    ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO),
                        TAG, "spi_bus_initialize failed");

    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = LCD_PIN_CS,
        .dc_gpio_num = -1,
        .spi_mode = 3,
        .pclk_hz = LCD_QSPI_CLOCK_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = NULL,        /* esp_lvgl_port 会注册自己的完成回调 */
        .user_ctx = NULL,
        .lcd_cmd_bits = 32,
        .lcd_param_bits = 8,
        .flags = {
            .quad_mode = true,
        },
    };

    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(SPI2_HOST, &io_config, &s_lcd_io),
                        TAG, "esp_lcd_new_panel_io_spi failed");

    const spd2010_vendor_config_t vendor_config = {
        .flags = {
            .use_qspi_interface = 1,
        },
    };

    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_PIN_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,
        .bits_per_pixel = LCD_BIT_PER_PIXEL,
        .vendor_config = (void *)&vendor_config,
    };

    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_jd9855(s_lcd_io, &panel_config, &s_lcd_panel),
                        TAG, "esp_lcd_new_panel_jd9855 failed");

    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_lcd_panel), TAG, "panel reset failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_lcd_panel), TAG, "panel init failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_lcd_panel, true), TAG, "panel on failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_set_gap(s_lcd_panel, 0, 0), TAG, "panel gap failed");

    s_ops.io_handle = s_lcd_io;
    s_ops.panel_handle = s_lcd_panel;

    ESP_LOGI(TAG, "QSPI 显示初始化完成");
    return ESP_OK;
}

const bsp_display_ops_t *bsp_display_get_ops(void)
{
    return &s_ops;
}
