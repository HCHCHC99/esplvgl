/**
 *******************************************************************************
 * @file  bsp/panel/panel.h
 * @brief 面板抽象（当前只有 JD9855 一颗，但接口按"可替换"设计）。
 *******************************************************************************
 */
#ifndef PANEL_H
#define PANEL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "bsp_lcd.h"

#define DCS_CASET                      (0x2AU)
#define DCS_RASET                      (0x2BU)
#define DCS_RAMWR                      (0x2CU)

/* 面板初始化（内部含上电等待 + 厂商完整寄存器表 + 开显示） */
int32_t panel_init(void);

/* 设置 GRAM 窗口（参数是面板坐标，不含偏移） */
void panel_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);

/* 写一块 RGB565（**小端**，即 LVGL 的原生格式），内部做偏移 + 大小端交换 */
void panel_draw_bitmap(const uint8_t *rgb565_le, uint16_t x, uint16_t y,
                       uint16_t w, uint16_t h);

/* 全屏纯色填充 */
void panel_fill(uint16_t rgb565);

#ifdef __cplusplus
}
#endif

#endif /* PANEL_H */
