/**
 *******************************************************************************
 * @file  main.c
 * @brief HC32F460 + JD9855(360x360, QSPI 1-4-4) + CST820(I2C1) + LVGL v9
 *
 *  运行顺序（也是推荐的点亮顺序）：
 *    0. 时钟 200MHz + SystemCoreClockUpdate + SysTick 1ms
 *    1. 总线初始化（用户已有的 Lcd_Init）+ 面板初始化（厂商寄存器表）
 *    2. 纯硬件自检彩条（不经 LVGL，用来判断像素流/颜色顺序/镜像）
 *    3. lv_init + 显示端口 + 输入端口
 *    4. 建 UI，进 lv_timer_handler 主循环
 *
 *  s_self_test_only:
 *    0 = 画一帧彩条后继续进 LVGL（正常跑 UI）
 *    1 = 只画彩条然后停住（静态看图，排查花屏/镜像）
 *******************************************************************************
 */
/* USER CODE BEGIN Header */

/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* USER CODE BEGIN Includes */
#include "lvgl.h"
#include "bsp_lcd.h"
#include "panel.h"
#include "bsp_tick.h"
#include "bsp_touch.h"
#include "lv_port_display.h"
#include "lv_port_indev.h"
/* USER CODE END Includes */

/* USER CODE BEGIN PD */
/* 0 = 画一帧彩条后继续跑 LVGL（正常）；1 = 只画彩条然后停住（静态看图排错） */
static const uint8_t s_self_test_only = 0U;
/* USER CODE END PD */

/* USER CODE BEGIN PV */
static int32_t s_tp_ret;            /* touch_init() 返回值，屏上会显示 OK/ERR */
/* USER CODE END PV */

/* USER CODE BEGIN 0 */

/* ---------------------------------------------------------------------------
 * 时钟：XTAL 8MHz -> MPLL 400MHz -> /2 = HCLK 200MHz
 *   分频：PCLK0=200M / PCLK1=100M / PCLK2=50M / PCLK3=50M / PCLK4=100M
 *   注意：切到 PLL 后必须调用 SystemCoreClockUpdate()，
 *         DDL 的 SysTick_Init()/DelayMS() 都靠 SystemCoreClock 算 reload。
 * ------------------------------------------------------------------------- */
static void App_ClkCfg(void)
{
    CLK_SetClockDiv(CLK_BUS_CLK_ALL, (CLK_HCLK_DIV1 | CLK_EXCLK_DIV2 | CLK_PCLK0_DIV1 | CLK_PCLK1_DIV2 | \
                                      CLK_PCLK2_DIV4 | CLK_PCLK3_DIV4 | CLK_PCLK4_DIV2));
    SRAM_SetWaitCycle(SRAM_SRAM_ALL, SRAM_WAIT_CYCLE1, SRAM_WAIT_CYCLE1);
    SRAM_SetWaitCycle(SRAM_SRAMH, SRAM_WAIT_CYCLE0, SRAM_WAIT_CYCLE0);
    EFM_SetWaitCycle(EFM_WAIT_CYCLE5);

    stc_clock_xtal_init_t stcXtalInit;
    (void)CLK_XtalStructInit(&stcXtalInit);
    stcXtalInit.u8State      = CLK_XTAL_ON;
    stcXtalInit.u8Drv        = CLK_XTAL_DRV_HIGH;
    stcXtalInit.u8Mode       = CLK_XTAL_MD_OSC;
    stcXtalInit.u8StableTime = CLK_XTAL_STB_2MS;
    (void)CLK_XtalInit(&stcXtalInit);

    stc_clock_pll_init_t stcMPLLInit;
    (void)CLK_PLLStructInit(&stcMPLLInit);
    stcMPLLInit.PLLCFGR = 0UL;
    stcMPLLInit.PLLCFGR_f.PLLM = (1UL - 1UL);
    stcMPLLInit.PLLCFGR_f.PLLN = (50UL - 1UL);
    stcMPLLInit.PLLCFGR_f.PLLP = (2UL - 1UL);
    stcMPLLInit.PLLCFGR_f.PLLQ = (2UL - 1UL);
    stcMPLLInit.PLLCFGR_f.PLLR = (2UL - 1UL);
    stcMPLLInit.PLLCFGR_f.PLLSRC = CLK_PLL_SRC_XTAL;
    stcMPLLInit.u8PLLState     = CLK_PLL_ON;
    (void)CLK_PLLInit(&stcMPLLInit);

    /* 126~200MHz 需要 3 个等待周期 */
    GPIO_SetReadWaitCycle(GPIO_RD_WAIT3);
    PWC_HighSpeedToHighPerformance();
    CLK_SetSysClockSrc(CLK_SYSCLK_SRC_PLL);
    SystemCoreClockUpdate();        /* 让 SystemCoreClock = 200MHz */
}

/* ---------------------------------------------------------------------------
 * UI（默认字体 montserrat_14 只有 ASCII，别写中文，否则全是空白）
 * ------------------------------------------------------------------------- */
static lv_obj_t *s_lbl_click;
static lv_obj_t *s_lbl_point;
static uint32_t  s_click_cnt;

static void btn_event_cb(lv_event_t *e)
{
    if (LV_EVENT_CLICKED == lv_event_get_code(e)) {
        s_click_cnt++;
        lv_label_set_text_fmt(s_lbl_click, "Clicks: %u", (unsigned)s_click_cnt);
    }
}

static void point_timer_cb(lv_timer_t *t)
{
    lv_point_t p;
    lv_indev_t *indev = lv_port_indev_get();

    (void)t;
    if (NULL == indev) {
        return;
    }
    lv_indev_get_point(indev, &p);
    lv_label_set_text_fmt(s_lbl_point, "X:%3d Y:%3d %s",
                          (int)p.x, (int)p.y,
                          (LV_INDEV_STATE_PRESSED == lv_indev_get_state(indev)) ? "DOWN" : "UP");
}

static void ui_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_t *title;
    lv_obj_t *info;
    lv_obj_t *btn;
    lv_obj_t *btn_lbl;
    lv_obj_t *slider;

    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0E1622), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* 圆屏：可见区是内切圆，四角看不见，所以顶部内容要往里收 */
    title = lv_label_create(scr);
    lv_label_set_text(title, "HC32F460 / JD9855");
    lv_obj_set_style_text_color(title, lv_color_hex(0x53D8FF), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 34);

    info = lv_label_create(scr);
    lv_label_set_text_fmt(info, "QSPI 1-4-4  %uM  TP:%s",
                          (unsigned)(lcd_bus_sck_hz() / 1000000UL),
                          (0 == s_tp_ret) ? "OK" : "ERR");
    lv_obj_set_style_text_color(info, lv_color_hex(0x5C7080), 0);
    lv_obj_align(info, LV_ALIGN_TOP_MID, 0, 58);

    s_lbl_point = lv_label_create(scr);
    lv_label_set_text(s_lbl_point, "X:  0 Y:  0");
    lv_obj_set_style_text_color(s_lbl_point, lv_color_hex(0x7A8B9A), 0);
    lv_obj_align(s_lbl_point, LV_ALIGN_TOP_MID, 0, 84);

    s_lbl_click = lv_label_create(scr);
    lv_label_set_text(s_lbl_click, "Clicks: 0");
    lv_obj_align(s_lbl_click, LV_ALIGN_CENTER, 0, -44);

    btn = lv_button_create(scr);
    lv_obj_set_size(btn, 140, 140);
    lv_obj_align(btn, LV_ALIGN_CENTER, 0, 40);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1F6FEB), 0);
    btn_lbl = lv_label_create(btn);
    lv_label_set_text(btn_lbl, "TAP");
    lv_obj_center(btn_lbl);
    lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_CLICKED, NULL);

    slider = lv_slider_create(scr);
    lv_obj_set_width(slider, 220);
    lv_obj_align(slider, LV_ALIGN_BOTTOM_MID, 0, -48);
    lv_slider_set_range(slider, 0, 100);
    lv_slider_set_value(slider, 30, LV_ANIM_OFF);

    lv_timer_create(point_timer_cb, 100, NULL);
}

/* USER CODE END 0 */

/**
 * @brief  Main function of the project
 */
int32_t main(void)
{
    LL_PERIPH_WE(LL_PERIPH_ALL);

    /* 0. 时钟 + 时基 */
    App_ClkCfg();
    bsp_tick_init();                    /* 必须在时钟定下来之后 */

    /* 1. 总线 + 面板 */
    lcd_bus_init();                     /* 内部调用已有的 Lcd_Init() */
    (void)panel_init();
    DDL_DelayMS(20U);

    /* 2. 纯硬件自检：8 条竖彩条 */
    lv_port_display_test_pattern();

    if (0U != s_self_test_only) {
        for (;;) {
            ;
        }
    }

    /* 3. LVGL */
    lv_init();
    lv_tick_set_cb(bsp_tick_get_ms);
    lv_port_display_init();
    s_tp_ret = lv_port_indev_init();    /* 触摸失败也继续跑，只是点不动 */

    /* 4. UI + 主循环 */
    ui_create();

    LL_PERIPH_WP(LL_PERIPH_ALL);

    for (;;) {
        uint32_t u32IdleMs = lv_timer_handler();

        /* 没活干时睡一下，上限 10ms 保证触摸响应 */
        if (0U == u32IdleMs) {
            u32IdleMs = 1U;
        }
        if (u32IdleMs > 10U) {
            u32IdleMs = 10U;
        }
        DDL_DelayMS(u32IdleMs);
    }
}

/*******************************************************************************
 * EOF
 ******************************************************************************/
