/**
 *******************************************************************************
 * @file  bsp/touch/bsp_touch.h
 * @brief CST820 自电容单点触摸（I2C1: SCL=PA0 / SDA=PA1）。
 *******************************************************************************
 */
#ifndef BSP_TOUCH_H
#define BSP_TOUCH_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 返回 0 = OK；-1 = I2C 初始化失败；-2 = 探测不到（接线/上拉问题） */
int32_t touch_init(void);

/* 读一次触摸：返回 1 = 按下（x/y 已映射到 LVGL 坐标），0 = 抬起 */
uint8_t touch_read(uint16_t *x, uint16_t *y);

/* 读芯片 ID（调试用；有的批次不支持） */
int32_t touch_read_id(uint8_t *id);

#ifdef __cplusplus
}
#endif

#endif /* BSP_TOUCH_H */
