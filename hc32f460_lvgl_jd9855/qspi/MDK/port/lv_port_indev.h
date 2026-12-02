/**
 *******************************************************************************
 * @file  port/lv_port_indev.h
 * @brief CST820 -> lv_indev(POINTER)。
 *******************************************************************************
 */
#ifndef LV_PORT_INDEV_H
#define LV_PORT_INDEV_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

int32_t lv_port_indev_init(void);
lv_indev_t *lv_port_indev_get(void);

#ifdef __cplusplus
}
#endif

#endif /* LV_PORT_INDEV_H */
