/**
 *******************************************************************************
 * @file  port/lv_port_display.c
 * @brief LVGL v9 显示端口：partial 单缓冲 + flush 回调。
 *
 *  为什么必须 PARTIAL：
 *    360x360x2 = 259200 B 的单帧缓冲放不进 192KB SRAM。
 *    这里用 360 x 40 行 x 2 = 28800 B 的局部缓冲，LVGL 按脏矩形切块，
 *    每次最多推 40 行。
 *
 *  为什么单缓冲就够：
 *    QSPI 直连是 CPU 逐字节写的**阻塞**过程，双缓冲换不来并行，
 *    只会白吃 28.8KB RAM。等以后上 DMA 再加第二块才划算。
 *******************************************************************************
 */

#include "lv_port_display.h"
#include "bsp_lcd.h"
#include "panel.h"

/* 局部刷新缓冲行数：40 行 = 28800B。改成 60 行 = 43200B 也能跑（RAM 够）。 */
enum { BUF_LINES = 40 };

static lv_display_t *s_disp;
static uint8_t s_disp_buf[LCD_PANEL_W * BUF_LINES * 2] LV_ATTRIBUTE_MEM_ALIGN;

/**
 * @brief LVGL 交来一块渲染好的 RGB565（小端）区域，写进面板 GRAM。
 *        panel_draw_bitmap() 内部完成：设窗口 -> 0x2C -> 像素流
 *        （总线层做小端 -> MSB first 交换）。
 */
static void disp_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    uint16_t w = (uint16_t)lv_area_get_width(area);
    uint16_t h = (uint16_t)lv_area_get_height(area);

    if ((w > 0U) && (h > 0U)) {
        panel_draw_bitmap(px_map, (uint16_t)area->x1, (uint16_t)area->y1, w, h);
    }

    /* 总线是阻塞写，函数返回时数据已全部发完，可以直接通知就绪 */
    lv_display_flush_ready(disp);
}

void lv_port_display_init(void)
{
    s_disp = lv_display_create(LCD_PANEL_W, LCD_PANEL_H);
    if (NULL == s_disp) {
        return;
    }

    /* JD9855 初始化表里 0x3A = 0x55 即 RGB565。
     * 实测红蓝互换别改这里，改 panel_jd9855.c 的 0x36（或上 0x08）。 */
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);

    lv_display_set_buffers(s_disp, s_disp_buf, NULL, sizeof(s_disp_buf),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    lv_display_set_flush_cb(s_disp, disp_flush_cb);
}

lv_display_t *lv_port_display_get(void)
{
    return s_disp;
}

/**
 * @brief 纯硬件自检图案：8 条竖彩条（不经 LVGL）。
 *
 *  判读方法：
 *    全黑                      -> 像素流没进 GRAM（查 CS=PB1 / QSCK=PB14 / FUNC_7）
 *    颜色顺序反了（红蓝互换）  -> 0x36 再或上 0x08（BGR）
 *    彩条左右颠倒              -> 0x36 的 MX 反了
 *    只有左/右半屏有内容       -> 窗口列地址不对
 */
void lv_port_display_test_pattern(void)
{
    static const uint16_t colors[8] = {
        0xFFFFU, 0xFFE0U, 0x07FFU, 0x07E0U, 0xF81FU, 0xF800U, 0x001FU, 0x0000U
    };
    const uint16_t bar_w = (uint16_t)(LCD_PANEL_W / 8U);
    uint16_t i;

    for (i = 0U; i < 8U; i++) {
        uint16_t x0 = (uint16_t)(i * bar_w);
        uint16_t x1 = (uint16_t)((i == 7U) ? (LCD_PANEL_W - 1U) : (x0 + bar_w - 1U));

        panel_set_window(x0, 0U, x1, (uint16_t)(LCD_PANEL_H - 1U));
        lcd_bus_fill(DCS_RAMWR, colors[i],
                     (uint32_t)(x1 - x0 + 1U) * (uint32_t)LCD_PANEL_H);
    }
}

/*******************************************************************************
 * EOF
 ******************************************************************************/
