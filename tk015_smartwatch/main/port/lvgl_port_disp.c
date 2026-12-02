/**
 ****************************************************************************************************
 * @file        lvgl_port_disp.c
 * @brief       LVGL 显示端口：把不透明的显示句柄交给 esp_lvgl_port
 ****************************************************************************************************
 */

#include "config.h"
#include "lvgl_port_disp.h"

#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lvgl_port.h"
#include "esp_check.h"
#include "esp_log.h"

#define TAG "PORT_DISP"

esp_err_t lvgl_port_disp_init(const bsp_display_ops_t *disp_ops)
{
    if (disp_ops == NULL || disp_ops->io_handle == NULL || disp_ops->panel_handle == NULL)
    {
        return ESP_ERR_INVALID_ARG;
    }

    const lvgl_port_cfg_t lvgl_cfg = {
        .task_priority = LVGL_TASK_PRIORITY,
        .task_stack = LVGL_TASK_STACK_SIZE,
        .task_affinity = LVGL_TASK_AFFINITY,
        .task_max_sleep_ms = LVGL_TASK_MAX_SLEEP_MS,
        .timer_period_ms = LVGL_TICK_PERIOD_MS,
    };

    ESP_RETURN_ON_ERROR(lvgl_port_init(&lvgl_cfg), TAG, "lvgl_port_init failed");

    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = (esp_lcd_panel_io_handle_t)disp_ops->io_handle,
        .panel_handle = (esp_lcd_panel_handle_t)disp_ops->panel_handle,
        .buffer_size = LCD_H_RES * LCD_BUFFER_LINES,
        .double_buffer = LCD_DOUBLE_BUFFER,
        .trans_size = 0,
        .hres = LCD_H_RES,
        .vres = LCD_V_RES,
        .monochrome = 0,
        .color_format = LV_COLOR_FORMAT_RGB565,
        .rotation = {
            .swap_xy = LCD_SWAP_XY,
            .mirror_x = LCD_MIRROR_X,
            .mirror_y = LCD_MIRROR_Y,
        },
        .flags = {
            .buff_dma = 1,
            .buff_spiram = 0,
            .sw_rotate = 0,
            .swap_bytes = LCD_SWAP_BYTES,
            .full_refresh = 0,
            .direct_mode = 0,
        },
    };

    lv_display_t *disp = lvgl_port_add_disp(&disp_cfg);
    if (disp == NULL)
    {
        ESP_LOGE(TAG, "lvgl_port_add_disp failed");
        return ESP_FAIL;
    }

    return ESP_OK;
}
