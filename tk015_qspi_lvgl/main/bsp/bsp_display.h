/**
 ****************************************************************************************************
 * @file        bsp_display.h
 * @brief       QSPI 显示驱动层接口
 ****************************************************************************************************
 */

#ifndef BSP_DISPLAY_H
#define BSP_DISPLAY_H

#include "bsp_iface.h"

esp_err_t bsp_display_init(void);
const bsp_display_ops_t *bsp_display_get_ops(void);

#endif
