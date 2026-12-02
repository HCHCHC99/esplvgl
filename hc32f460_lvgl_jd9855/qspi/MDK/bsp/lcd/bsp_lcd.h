/**
 *******************************************************************************
 * @file  bsp/lcd/bsp_lcd.h
 * @brief 显示总线接口（HC32F460 QSPI 直连通信 -> JD9855）。
 *
 *  ── 硬件 ──────────────────────────────────────────────────────────────
 *    PIN    : QSSN=PB1 / QSCK=PB14 / QSIO0=PB13 / QSIO1=PB12
 *             QSIO2=PB10 / QSIO3=PB2，全部 GPIO_FUNC_7（芯片固定，不可改）
 *    PANEL  : JD9855，360x360，RGB565，GRAM 无偏移
 *    FRAME  : 1-4-4 —— 指令 0x38 走 1 线 8 拍，
 *             地址段 {0x00, CMD, 0x00} 与数据走 4 线。
 *
 *  ── 可调项都在实现文件里，这里不提供编译开关 ──────────────────────────
 *    QSCK 速率  : bsp/lcd/lcd_drv.c 的 App_QSPICfg()（默认 HCLK/10 = 20MHz）
 *    方向 / 颜色: bsp/panel/panel_jd9855.c 的 panel_init()（默认 0 度 + RGB）
 *    触摸方向   : bsp/touch/bsp_touch.c 的 touch_read()
 *    缓冲行数   : port/lv_port_display.c 的 BUF_LINES
 *******************************************************************************
 */
#ifndef BSP_LCD_H
#define BSP_LCD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include "hc32_ll.h"

/* 面板原生分辨率（GRAM 真实大小，与 UI 旋转无关） */
enum {
    LCD_PANEL_W = 360,
    LCD_PANEL_H = 360
};

/* 引脚 + QSPI 外设初始化（内部调用 lcd_drv.c 的 Lcd_Init()） */
void lcd_bus_init(void);

/* 命令 */
void lcd_bus_cmd(uint8_t cmd);
void lcd_bus_cmd_params(uint8_t cmd, const uint8_t *data, uint32_t len);

/* 像素流：设好窗口后 begin -> send* -> end，中间 CS 一直有效 */
void lcd_bus_begin_pixels(uint8_t ram_cmd);
void lcd_bus_send_pixels(const uint8_t *rgb565_le, uint32_t len_byte);
void lcd_bus_end_pixels(void);

/* 纯色填充（pixel_cnt 个像素） */
void lcd_bus_fill(uint8_t ram_cmd, uint16_t rgb565, uint32_t pixel_cnt);

/* 当前 QSCK 频率（诊断用） */
uint32_t lcd_bus_sck_hz(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_LCD_H */
