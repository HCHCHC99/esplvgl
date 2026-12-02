/**
 *******************************************************************************
 * @file  bsp/panel/panel_jd9855.c
 * @brief JD9855（模组 TK015F5785，1.5" 360x360 圆屏）初始化与刷屏。
 *
 *  初始化表来源：厂商例程 STM32_TK015F5785_LCD_模拟QSPI_std 的 LCD_Initial()，
 *  逐条原样转写。与之相比只有两处差异：
 *    1. 厂商的 0x35（开 TE）没带参数、本固件也不用 TE，省略；
 *    2. 厂商最后的 0x2A/0x2B 全屏窗口保留（它同时证明了 ofs = (0,0)）。
 *
 *  上电：
 *    厂商流程**没有软复位**（模组没有 RST 脚），只是上电后延时 100+200+10ms
 *    再开始发命令。这里保持一致，不要自作主张加 0x01 SWRESET。
 *******************************************************************************
 */

#include "panel.h"
#include "bsp_lcd.h"

/* 初始化表项：命令 / 参数长度 / 参数 / 之后延时(ms) */
typedef struct {
    uint8_t  cmd;
    uint8_t  len;
    uint8_t  data[32];
    uint16_t delay_ms;
} panel_init_cmd_t;

static const panel_init_cmd_t jd9855_init_cmd[] = {
    /* ---- 解锁：0xDF 密钥 {0x98,0x55} 即 "9855" ---- */
    {0xDEU,  1U, {0x00U}, 0U},
    {0xDFU,  2U, {0x98U, 0x55U}, 0U},

    /* ---- 读通道 / 帧率 ---- */
    {0xCEU,  2U, {0x0DU, 0x00U}, 0U},               /* 00 = D1 read 模式 */
    {0xD8U,  2U, {0x08U, 0x00U}, 0U},
    {0xB2U,  1U, {0x30U}, 0U},                      /* FMA 帧率控制 */

    /* ---- 电源 / 偏压（+VOP=4.8V, -VOP=-4.8V） ---- */
    {0xB7U,  4U, {0x01U, 0x35U, 0x01U, 0x5DU}, 0U},

    /* ---- 升压环路（AVDD/VGH/VGL: +15V / -10V） ---- */
    {0xBBU,  6U, {0x1BU, 0x64U, 0xE3U, 0x34U, 0x3EU, 0xF3U}, 0U},
    {0xBCU,  4U, {0x00U, 0x1AU, 0xF3U, 0xC0U}, 0U},
    {0xC0U,  2U, {0x22U, 0xC1U}, 0U},

    /* ---- 源极驱动 ---- */
    {0xC3U, 11U, {0x00U, 0x01U, 0x8DU, 0x0BU, 0x08U, 0x48U, 0x07U, 0x04U,
                  0x62U, 0x30U, 0x30U}, 0U},

    /* ---- 栅极驱动 ---- */
    {0xC4U, 11U, {0x40U, 0x00U, 0xADU, 0x68U, 0x37U, 0x07U, 0x04U, 0x16U,
                  0x43U, 0x07U, 0x04U}, 0U},

    /* ---- Gamma（G2.5，正/负各 16 组，共 32B） ---- */
    {0xC8U, 32U, {0x3FU, 0x2DU, 0x22U, 0x1DU, 0x1DU, 0x1FU, 0x1BU, 0x1CU,
                  0x1BU, 0x1BU, 0x17U, 0x0DU, 0x09U, 0x05U, 0x01U, 0x02U,
                  0x3FU, 0x2DU, 0x22U, 0x1DU, 0x1DU, 0x1FU, 0x1BU, 0x1CU,
                  0x1BU, 0x1BU, 0x17U, 0x0DU, 0x09U, 0x05U, 0x01U, 0x02U}, 0U},

    /* ---- 时序参数 ---- */
    {0xD3U,  2U, {0x28U, 0x13U}, 0U},
    {0xD9U,  6U, {0x00U, 0x00U, 0xFFU, 0x00U, 0xF0U, 0x00U}, 0U},

    /* ---- 切到 Page 1 ---- */
    {0xDEU,  1U, {0x01U}, 0U},
    {0xB7U,  8U, {0x17U, 0xA7U, 0x64U, 0x3BU, 0x06U, 0x36U, 0x18U, 0x18U}, 0U},
    {0xBEU,  1U, {0x00U}, 0U},
    {0xC1U,  4U, {0x04U, 0x40U, 0x90U, 0x08U}, 0U},
    {0xC2U,  4U, {0x00U, 0x16U, 0xDAU, 0xE7U}, 0U},
    {0xC4U,  2U, {0x72U, 0x12U}, 0U},               /* R0PN=10 */
    {0xC7U,  6U, {0x00U, 0x00U, 0x02U, 0x32U, 0x10U, 0x32U}, 0U},
    {0xC8U,  6U, {0x00U, 0x00U, 0x0BU, 0x32U, 0x12U, 0x2EU}, 0U},   /* GDOFF */
    {0xC9U,  5U, {0x00U, 0x0AU, 0x08U, 0x06U, 0x04U}, 0U},
    {0xCAU,  5U, {0x1EU, 0x1FU, 0x10U, 0x17U, 0x18U}, 0U},
    {0xCBU,  5U, {0x01U, 0x0BU, 0x09U, 0x07U, 0x05U}, 0U},
    {0xCCU,  5U, {0x1EU, 0x1FU, 0x11U, 0x17U, 0x18U}, 0U},
    {0xCDU,  5U, {0x31U, 0x25U, 0x27U, 0x29U, 0x2BU}, 0U},
    {0xCEU,  5U, {0x3FU, 0x3EU, 0x21U, 0x37U, 0x38U}, 0U},
    {0xCFU,  5U, {0x30U, 0x24U, 0x26U, 0x28U, 0x2AU}, 0U},
    {0xD0U,  5U, {0x3FU, 0x3EU, 0x20U, 0x37U, 0x38U}, 0U},
    {0xD1U,  5U, {0x06U, 0x30U, 0xA5U, 0xDBU, 0x30U}, 0U},
    {0xD3U,  6U, {0x3BU, 0x08U, 0x00U, 0x00U, 0x00U, 0x00U}, 0U},
    {0xD4U,  6U, {0x67U, 0x00U, 0x00U, 0x01U, 0x00U, 0x01U}, 0U},
    {0xD5U,  7U, {0x10U, 0x10U, 0x07U, 0x07U, 0x0FU, 0x94U, 0x26U}, 0U},
    {0xD6U,  3U, {0x00U, 0x00U, 0x40U}, 0U},
    {0xD7U,  3U, {0x01U, 0x84U, 0x20U}, 0U},

    /* ---- 切到 Page 2 ---- */
    {0xDEU,  1U, {0x02U}, 0U},
    {0xB6U,  1U, {0x1CU}, 0U},

    /* ---- 切回 Page 0 ---- */
    {0xDEU,  1U, {0x00U}, 0U},

    /* ---- 内部振荡 / 门驱动（厂商 0x4C 两拍写） ---- */
    {0x4DU,  1U, {0x00U}, 0U},
    {0x4EU,  1U, {0x00U}, 0U},
    {0x4FU,  1U, {0x00U}, 0U},
    {0x4CU,  1U, {0x01U}, 10U},
    {0x4CU,  1U, {0x00U}, 0U},

    /* ---- 全屏窗口 (0,0)-(359,359) ---- */
    {0x2AU,  4U, {0x00U, 0x00U, 0x01U, 0x67U}, 0U},
    {0x2BU,  4U, {0x00U, 0x00U, 0x01U, 0x67U}, 0U},

    /* ---- 方向 / 色彩：0x36=0x00 不旋转，0x3A=0x55 RGB565 ---- */
    {0x36U,  1U, {0x00U}, 0U},
    {0x3AU,  1U, {0x55U}, 0U},
    {0xDEU,  1U, {0x00U}, 0U},

    /* ---- 退出睡眠 + 开显示（厂商：0x11 等 120ms，0x29 等 10ms） ---- */
    {0x11U,  0U, {0x00U}, 120U},
    {0x29U,  0U, {0x00U}, 10U},
};

/* 初始化序列条数由 sizeof 直接算，见 panel_init() */

int32_t panel_init(void)
{
    const uint32_t cnt = (uint32_t)(sizeof(jd9855_init_cmd) / sizeof(jd9855_init_cmd[0]));
    uint32_t i;
    uint8_t u8Val;

    /* 0. 上电等待（厂商 100+200+10ms），模组无 RST，只等电源与内部 POR */
    DDL_DelayMS(310U);

    /* 1. 厂商初始化表 */
    for (i = 0UL; i < cnt; i++) {
        lcd_bus_cmd_params(jd9855_init_cmd[i].cmd,
                           jd9855_init_cmd[i].data,
                           (uint32_t)jd9855_init_cmd[i].len);
        if (0U != jd9855_init_cmd[i].delay_ms) {
            DDL_DelayMS((uint32_t)jd9855_init_cmd[i].delay_ms);
        }
    }

    /* 2. 方向与色深
     *    0x36 = 0x00 是 0 度不镜像（初始化表里也是 0x00）。
     *    ★ 改显示方向就改这一行：90 度 0x60 / 180 度 0xC0 / 270 度 0xA0
     *      （MX=0x40，MY=0x80，MV=0x20），红蓝互换再或上 0x08（BGR）。
     *      改完必须同步改 bsp/touch/bsp_touch.c 末尾的坐标映射，否则点不准。 */
    u8Val = 0x00U;
    lcd_bus_cmd_params(0x36U, &u8Val, 1UL);
    u8Val = 0x55U;                      /* 0x3A = 0x55 -> RGB565 */
    lcd_bus_cmd_params(0x3AU, &u8Val, 1UL);

    /* 3. 再确认一次显示开（序列末尾已发 0x29，重复无副作用） */
    lcd_bus_cmd(0x29U);
    DDL_DelayMS(20U);

    return 0;
}

void panel_set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t buf[4];

    buf[0] = (uint8_t)(x0 >> 8U); buf[1] = (uint8_t)(x0 & 0xFFU);
    buf[2] = (uint8_t)(x1 >> 8U); buf[3] = (uint8_t)(x1 & 0xFFU);
    lcd_bus_cmd_params(DCS_CASET, buf, 4UL);

    buf[0] = (uint8_t)(y0 >> 8U); buf[1] = (uint8_t)(y0 & 0xFFU);
    buf[2] = (uint8_t)(y1 >> 8U); buf[3] = (uint8_t)(y1 & 0xFFU);
    lcd_bus_cmd_params(DCS_RASET, buf, 4UL);
}

void panel_draw_bitmap(const uint8_t *rgb565_le, uint16_t x, uint16_t y,
                       uint16_t w, uint16_t h)
{
    uint16_t x0;
    uint16_t y0;

    if ((NULL == rgb565_le) || (0U == w) || (0U == h)) {
        return;
    }

    /* panel_draw_bitmap 的入参已经是面板坐标：本屏 GRAM 与可视区对齐，偏移为 0 */
    x0 = x;
    y0 = y;

    panel_set_window(x0, y0,
                     (uint16_t)(x0 + w - 1U), (uint16_t)(y0 + h - 1U));
    lcd_bus_begin_pixels(DCS_RAMWR);
    lcd_bus_send_pixels(rgb565_le, (uint32_t)w * (uint32_t)h * 2UL);
    lcd_bus_end_pixels();
}

void panel_fill(uint16_t rgb565)
{
    panel_set_window(0U, 0U,
                     (uint16_t)(LCD_PANEL_W - 1U),
                     (uint16_t)(LCD_PANEL_H - 1U));
    lcd_bus_fill(DCS_RAMWR, rgb565,
                 (uint32_t)LCD_PANEL_W * (uint32_t)LCD_PANEL_H);
}

/*******************************************************************************
 * EOF
 ******************************************************************************/
