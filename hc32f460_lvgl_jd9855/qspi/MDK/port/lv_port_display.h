/**
 *******************************************************************************
 * @file  port/lv_port_display.h
 * @brief LVGL v9 显示端口（JD9855 / QSPI 1-4-4）。
 *******************************************************************************
 */
#ifndef LV_PORT_DISPLAY_H
#define LV_PORT_DISPLAY_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl.h"

void lv_port_display_init(void);
lv_display_t *lv_port_display_get(void);

/* 不经过 LVGL 的纯硬件自检：8 条竖彩条，用来看颜色顺序/镜像/偏移 */
void lv_port_display_test_pattern(void);

#ifdef __cplusplus
}
#endif

#endif /* LV_PORT_DISPLAY_H */
