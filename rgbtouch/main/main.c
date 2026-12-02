/**
 ******************************************************************************
 * @file        main.c
 * @author      正点原子团队(ALIENTEK)
 * @version     V1.1
 * @date        2025-01-01
 * @brief       触摸屏实验
 * @license     Copyright (c) 2020-2032, 广州市星翼电子科技有限公司
 ******************************************************************************
 * @attention
 * 
 * 实验平台:正点原子 ESP32-S3 开发板
 * 在线视频:www.yuanzige.com
 * 技术论坛:www.openedv.com
 * 公司网址:www.alientek.com
 * 购买地址:openedv.taobao.com
 ******************************************************************************
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "touch.h"
#include "led.h"
#include "lcd.h"
#include "myiic.h"
#include "xl9555.h"
#include <stdio.h>
#include <string.h>


#define TOOLBAR_HEIGHT      40          /* 顶部工具栏高度 */
#define COLOR_COUNT         5           /* 画笔颜色数量 */
#define BRUSH_SIZE          4           /* 画笔粗细 */
#define ERASER_SIZE         12          /* 橡皮擦大小 */

typedef struct
{
    uint16_t x;
    uint16_t y;
    uint16_t w;
    uint16_t h;
} ui_rect_t;

static const uint16_t BRUSH_COLORS[COLOR_COUNT] = {RED, GREEN, BLUE, YELLOW, BLACK};
static uint16_t g_brush_color = RED;     /* 当前画笔颜色 */
static uint8_t  g_eraser = 0;            /* 1: 橡皮擦模式 */
static uint8_t  g_ui_visible = 1;        /* 1: 工具栏显示 */

static ui_rect_t g_rst_rect;
static ui_rect_t g_era_rect;
static ui_rect_t g_hide_rect;
static ui_rect_t g_show_rect;
static ui_rect_t g_swatch_rect[COLOR_COUNT];

/**
 * @brief       计算按钮位置
 * @param       无
 * @retval      无
 */
static void ui_layout(void)
{
    uint8_t i;

    g_rst_rect = (ui_rect_t){4, 6, 44, 28};

    for (i = 0; i < COLOR_COUNT; i++)
    {
        g_swatch_rect[i] = (ui_rect_t){56 + i * 32, 6, 28, 28};
    }

    g_era_rect  = (ui_rect_t){220, 6, 44, 28};
    g_hide_rect = (ui_rect_t){lcddev.width - 60, 6, 56, 28};
    g_show_rect = (ui_rect_t){lcddev.width - 60, 4, 56, 28};
}

/**
 * @brief       判断坐标是否在矩形内
 * @param       r: 矩形
 * @param       x,y: 坐标
 * @retval      1: 在内部; 0: 在外部
 */
static uint8_t ui_in_rect(ui_rect_t r, uint16_t x, uint16_t y)
{
    return (x >= r.x) && (x < (r.x + r.w)) && (y >= r.y) && (y < (r.y + r.h));
}

/**
 * @brief       绘制一个文字按钮
 * @param       r: 按钮区域
 * @param       text: 文字
 * @param       color: 文字颜色
 * @param       bg: 背景颜色
 * @retval      无
 */
static void ui_button(ui_rect_t r, const char *text, uint16_t color, uint16_t bg)
{
    uint16_t tw = strlen(text) * 8;
    uint16_t tx = r.x + (r.w > tw ? (r.w - tw) / 2 : 0);
    uint16_t ty = r.y + (r.h > 16 ? (r.h - 16) / 2 : 0);

    lcd_fill(r.x, r.y, r.x + r.w - 1, r.y + r.h - 1, bg);
    lcd_draw_rectangle(r.x, r.y, r.x + r.w - 1, r.y + r.h - 1, BLUE);
    lcd_show_string(tx, ty, r.w, 16, 16, (char *)text, color);
}

/**
 * @brief       绘制顶部工具栏
 * @param       无
 * @retval      无
 */
static void ui_draw_toolbar(void)
{
    uint8_t i;

    ui_layout();

    lcd_fill(0, 0, lcddev.width - 1, TOOLBAR_HEIGHT - 1, LGRAY);

    ui_button(g_rst_rect, "CLR", BLUE, WHITE);
    ui_button(g_era_rect, "ERA", g_eraser ? RED : BLUE, WHITE);
    ui_button(g_hide_rect, "HIDE", BLUE, WHITE);

    for (i = 0; i < COLOR_COUNT; i++)
    {
        lcd_fill(g_swatch_rect[i].x, g_swatch_rect[i].y,
                 g_swatch_rect[i].x + g_swatch_rect[i].w - 1,
                 g_swatch_rect[i].y + g_swatch_rect[i].h - 1,
                 BRUSH_COLORS[i]);
        lcd_draw_rectangle(g_swatch_rect[i].x, g_swatch_rect[i].y,
                           g_swatch_rect[i].x + g_swatch_rect[i].w - 1,
                           g_swatch_rect[i].y + g_swatch_rect[i].h - 1,
                           BLACK);

        if (!g_eraser && (g_brush_color == BRUSH_COLORS[i]))
        {
            lcd_draw_rectangle(g_swatch_rect[i].x - 2, g_swatch_rect[i].y - 2,
                               g_swatch_rect[i].x + g_swatch_rect[i].w + 1,
                               g_swatch_rect[i].y + g_swatch_rect[i].h + 1,
                               BLUE);
        }
    }
}

/**
 * @brief       工具栏隐藏时, 绘制右上角的显示按钮
 * @param       无
 * @retval      无
 */
static void ui_draw_show_button(void)
{
    ui_layout();

    lcd_fill(0, 0, lcddev.width - 1, TOOLBAR_HEIGHT - 1, WHITE);
    ui_button(g_show_rect, "SHOW", BLUE, LGRAY);
}

/**
 * @brief       清屏并恢复画板界面
 * @param       无
 * @retval      无
 */
static void ui_refresh_canvas(void)
{
    lcd_clear(WHITE);

    if (g_ui_visible)
    {
        ui_draw_toolbar();
    }
    else
    {
        ui_draw_show_button();
    }
}

/**
 * @brief       处理工具栏上的触摸
 * @param       x,y: 触摸坐标
 * @retval      无
 */
static void ui_handle_toolbar(uint16_t x, uint16_t y)
{
    uint8_t i;

    if (ui_in_rect(g_rst_rect, x, y))
    {
        ui_refresh_canvas();
        return;
    }

    if (ui_in_rect(g_era_rect, x, y))
    {
        g_eraser = !g_eraser;
        ui_draw_toolbar();
        return;
    }

    if (ui_in_rect(g_hide_rect, x, y))
    {
        g_ui_visible = 0;
        ui_draw_show_button();
        return;
    }

    for (i = 0; i < COLOR_COUNT; i++)
    {
        if (ui_in_rect(g_swatch_rect[i], x, y))
        {
            g_brush_color = BRUSH_COLORS[i];
            g_eraser = 0;
            ui_draw_toolbar();
            return;
        }
    }
}

/**
 * @brief       画粗线
 * @param       x1,y1: 起点坐标
 * @param       x2,y2: 终点坐标
 * @param       size : 线条粗细程度
 * @param       color: 线的颜色
 * @retval      无
 */
void lcd_draw_bline(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2, uint8_t size, uint32_t color)
{
    uint16_t t;
    int xerr = 0, yerr = 0, delta_x, delta_y, distance;
    int incx, incy, row, col;

    delta_x = x2 - x1;                          /* 计算坐标增量 */
    delta_y = y2 - y1;
    row = x1;
    col = y1;

    if (delta_x > 0)
    {
        incx = 1;                               /* 设置单步方向 */
    }
    else if (delta_x == 0)
    {
        incx = 0;                               /* 垂直线 */
    }
    else
    {
        incx = -1;
        delta_x = -delta_x;
    }

    if (delta_y > 0)
    {
        incy = 1;
    }
    else if (delta_y == 0)
    {
        incy = 0;                               /* 水平线 */
    }
    else
    {
        incy = -1;
        delta_y = -delta_y;
    }

    if (delta_x > delta_y)
    {
        distance = delta_x;                     /* 选取基本增量坐标轴 */
    }
    else
    {
        distance = delta_y;
    }

    for (t = 0; t <= distance + 1; t++)         /* 画线输出 */
    {
        lcd_fill_circle(row, col, size, color);

        xerr += delta_x;
        yerr += delta_y;

        if (xerr > distance)
        {
            xerr -= distance;
            row += incx;
        }

        if (yerr > distance)
        {
            yerr -= distance;
            col += incy;
        }
    }
}

/**
 * @brief       电容触摸屏测试函数
 * @param       无
 * @retval      无
 */
void ctp_test(void)
{
    uint8_t t = 0;
    uint16_t lastpos[10][2];    /* 最后一次的数据 */
    uint8_t ui_lock[10] = {0};  /* 1: 该触点从工具栏按下, 松开前不画线 */
    uint8_t maxp = 5;

    for (t = 0; t < 10; t++)
    {
        lastpos[t][0] = 0xFFFF;
        lastpos[t][1] = 0xFFFF;
    }

    while (1)
    {
        gt9xxx_wait_int(5);     /* 等待触摸中断, 超时则轮询一次 */
        tp_dev.scan(0);

        for (t = 0; t < maxp; t++)
        {
            if ((tp_dev.sta) & (1 << t))
            {
                if (tp_dev.x[t] >= lcddev.width || tp_dev.y[t] >= lcddev.height)     /* 坐标在屏幕范围内 */
                {
                    continue;
                }

                if (ui_lock[t])
                {
                    continue;
                }

                if (g_ui_visible && (tp_dev.y[t] < TOOLBAR_HEIGHT))     /* 工具栏区域 */
                {
                    if (lastpos[t][0] == 0xFFFF)                        /* 按下时触发一次 */
                    {
                        ui_handle_toolbar(tp_dev.x[t], tp_dev.y[t]);
                    }

                    ui_lock[t] = 1;
                    lastpos[t][0] = tp_dev.x[t];
                    lastpos[t][1] = tp_dev.y[t];
                    continue;
                }

                if (!g_ui_visible && ui_in_rect(g_show_rect, tp_dev.x[t], tp_dev.y[t]))  /* 恢复工具栏 */
                {
                    if (lastpos[t][0] == 0xFFFF)
                    {
                        g_ui_visible = 1;
                        ui_draw_toolbar();
                    }

                    ui_lock[t] = 1;
                    lastpos[t][0] = tp_dev.x[t];
                    lastpos[t][1] = tp_dev.y[t];
                    continue;
                }

                if (lastpos[t][0] == 0xFFFF)
                {
                    lastpos[t][0] = tp_dev.x[t];
                    lastpos[t][1] = tp_dev.y[t];
                }
                else
                {
                    uint16_t color = g_eraser ? WHITE : g_brush_color;
                    uint8_t size = g_eraser ? ERASER_SIZE : BRUSH_SIZE;

                    lcd_draw_bline(lastpos[t][0], lastpos[t][1],
                                   tp_dev.x[t], tp_dev.y[t],
                                   size, color);
                    lastpos[t][0] = tp_dev.x[t];
                    lastpos[t][1] = tp_dev.y[t];
                }
            }
            else
            {
                lastpos[t][0] = 0xFFFF;
                lastpos[t][1] = 0xFFFF;
                ui_lock[t] = 0;
            }
        }
    }
}


/**
 * @brief       程序入口
 * @param       无
 * @retval      无
 */
void app_main(void)
{
    esp_err_t ret;

    ret = nvs_flash_init();     /* 初始化NVS */
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    led_init();                 /* LED初始化 */
    myiic_init();               /* IIC初始化 */
    xl9555_init();              /* XL9555初始化 */
    lcd_init();                 /* LCD屏初始化 */
    tp_dev.init();              /* 初始化触摸屏 */

    g_brush_color = RED;
    g_eraser = 0;
    g_ui_visible = 1;

    lcd_show_string(30, 50, 200, 16, 16, "ESP32-S3", RED);
    lcd_show_string(30, 70, 200, 16, 16, "TOUCH TEST", RED);
    lcd_show_string(30, 90, 200, 16, 16, "ATOM@ALIENTEK", RED);

    vTaskDelay(1500);

    ui_refresh_canvas();
    ctp_test();         /* 电容触摸屏测试 */
}
