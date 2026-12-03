/**
 ****************************************************************************************************
 * @file        bsp_iface.h
 * @brief       驱动层契约：只定义数据结构，不包含任何驱动实现
 ****************************************************************************************************
 */

#ifndef BSP_IFACE_H
#define BSP_IFACE_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* 显示驱动句柄对上层保持不透明，只有 port 层把它交给 esp_lvgl_port */
typedef struct
{
    void *io_handle;        /* 实际类型: esp_lcd_panel_io_handle_t */
    void *panel_handle;     /* 实际类型: esp_lcd_panel_handle_t */
} bsp_display_ops_t;

/* 触摸驱动只暴露一个同步读取接口，最多返回两个触摸点 */
typedef struct
{
    bool (*read)(uint16_t *x, uint16_t *y, uint16_t *x2, uint16_t *y2, uint8_t *points);
} bsp_touch_ops_t;

#endif
