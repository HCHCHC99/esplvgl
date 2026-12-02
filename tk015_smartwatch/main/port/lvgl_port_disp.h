/**
 ****************************************************************************************************
 * @file        lvgl_port_disp.h
 * @brief       LVGL 显示端口接口
 ****************************************************************************************************
 */

#ifndef LVGL_PORT_DISP_H
#define LVGL_PORT_DISP_H

#include "esp_err.h"
#include "bsp_iface.h"

esp_err_t lvgl_port_disp_init(const bsp_display_ops_t *disp_ops);

#endif
