/**
 ****************************************************************************************************
 * @file        lvgl_port_indev.c
 * @brief       LVGL 输入端口：只读共享内存，不直接访问触摸驱动
 ****************************************************************************************************
 */

#include "app_iface.h"
#include "lvgl_port_indev.h"

#include "lvgl.h"
#include "esp_lvgl_port.h"
#include "esp_log.h"

#define TAG "PORT_INDEV"

static void indev_read_cb(lv_indev_t *indev, lv_indev_data_t *data)
{
    static lv_coord_t last_x = 0;
    static lv_coord_t last_y = 0;
    app_touch_state_t state;

    (void)indev;

    app_state_get_touch(&state);

    /* 双指期间不向控件派发拖动；保持在最后一个有效点，避免坐标跳变 */
    if (state.points >= 2)
    {
        data->state = LV_INDEV_STATE_RELEASED;
        data->point.x = last_x;
        data->point.y = last_y;
        return;
    }

    if (state.pressed)
    {
        last_x = (lv_coord_t)state.x;
        last_y = (lv_coord_t)state.y;
        data->state = LV_INDEV_STATE_PRESSED;
    }
    else
    {
        data->state = LV_INDEV_STATE_RELEASED;
    }

    data->point.x = last_x;
    data->point.y = last_y;
}

void lvgl_port_indev_init(void)
{
    lvgl_port_lock(0);

    lv_indev_t *indev = lv_indev_create();
    if (indev == NULL)
    {
        ESP_LOGE(TAG, "lv_indev_create failed");
        lvgl_port_unlock();
        return;
    }

    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, indev_read_cb);
    lv_indev_set_disp(indev, lv_display_get_default());

    lvgl_port_unlock();
}
