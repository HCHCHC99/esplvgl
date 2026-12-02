/**
 *******************************************************************************
 * @file  port/lv_port_indev.c
 * @brief LVGL v9 输入端口：CST820 自电容单点触摸。
 *
 *  本板没有 INT 脚，所以每次 read_cb 都会真的走一次 I2C（约 0.25ms），
 *  由 LVGL 自己的 indev 定时器驱动（LV_DEF_REFR_PERIOD 量级），不要再额外开高频定时器。
 *******************************************************************************
 */

#include "lv_port_indev.h"
#include "bsp_touch.h"

static lv_indev_t *s_indev;
static int32_t s_last_x;
static int32_t s_last_y;

static void indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    uint16_t x = 0U;
    uint16_t y = 0U;

    (void)indev;

    if (0U != touch_read(&x, &y)) {
        s_last_x = (int32_t)x;
        s_last_y = (int32_t)y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        /* 抬起时保留上次坐标，否则 LVGL 会认为指针瞬移到 (0,0) */
        data->state = LV_INDEV_STATE_RELEASED;
    }

    data->point.x = s_last_x;
    data->point.y = s_last_y;
}

int32_t lv_port_indev_init(void)
{
    int32_t i32Ret = touch_init();

    s_indev = lv_indev_create();
    if (NULL == s_indev) {
        return -1;
    }

    lv_indev_set_type(s_indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(s_indev, indev_read_cb);

    /* 单点屏手感：拖动超过 10px 才算滑动；长按 400ms */
    lv_indev_set_scroll_limit(s_indev, 10U);
    lv_indev_set_long_press_time(s_indev, 400U);

    return i32Ret;
}

lv_indev_t *lv_port_indev_get(void)
{
    return s_indev;
}

/*******************************************************************************
 * EOF
 ******************************************************************************/
