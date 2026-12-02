/**
 ****************************************************************************************************
 * @file        app.c
 * @brief       业务层：初始化 UI，消费低频触摸事件
 ****************************************************************************************************
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "app_iface.h"
#include "app.h"
#include "config.h"

#include "lvgl.h"
#include "smartwatch_ui.h"
#include "esp_lvgl_port.h"
#include "esp_log.h"

#define TAG "APP"

static void app_task(void *arg)
{
    app_event_t evt;

    (void)arg;

    while (1)
    {
        if (app_event_receive(&evt, 1000))
        {
            switch (evt.type)
            {
            case APP_EVT_TOUCH_DOWN:
                ESP_LOGI(TAG, "TOUCH_DOWN (%u,%u)", evt.x, evt.y);
                break;

            case APP_EVT_TOUCH_UP:
                ESP_LOGI(TAG, "TOUCH_UP (%u,%u)", evt.x, evt.y);
                break;

            default:
                break;
            }
        }
    }
}

void app_start(void)
{
    /* UI 初始化必须在 LVGL 任务上下文中执行 */
    lvgl_port_lock(0);
    smartwatch_ui_create();
    lvgl_port_unlock();

    BaseType_t ret = xTaskCreatePinnedToCore(app_task, "app_task",
                                             APP_TASK_STACK_SIZE, NULL,
                                             APP_TASK_PRIORITY, NULL, 0);
    if (ret != pdPASS)
    {
        ESP_LOGE(TAG, "创建业务任务失败");
    }
}
