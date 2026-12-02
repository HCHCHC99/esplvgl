/**
 ****************************************************************************************************
 * @file        bsp_touch.h
 * @brief       CST820 触摸驱动层接口
 ****************************************************************************************************
 */

#ifndef BSP_TOUCH_H
#define BSP_TOUCH_H

#include "bsp_iface.h"

esp_err_t bsp_touch_init(void);
const bsp_touch_ops_t *bsp_touch_get_ops(void);

#endif
