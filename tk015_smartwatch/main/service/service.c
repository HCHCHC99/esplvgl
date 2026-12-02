/**
 ****************************************************************************************************
 * @file        service.c
 * @brief       中间层：轮询触摸驱动，更新共享内存，产生按下/抬起事件
 ****************************************************************************************************
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "app_iface.h"
#include "bsp_iface.h"
#include "config.h"
#include "service.h"

#include "esp_log.h"

#define TAG "SERVICE"

static portMUX_TYPE s_state_lock = portMUX_INITIALIZER_UNLOCKED;
static app_touch_state_t s_touch_state = {0};

static QueueHandle_t s_event_queue = NULL;
static const bsp_touch_ops_t *s_touch_ops = NULL;

void app_state_set_touch(uint16_t x, uint16_t y, bool pressed)
{
    portENTER_CRITICAL(&s_state_lock);
    s_touch_state.x = x;
    s_touch_state.y = y;
    s_touch_state.pressed = pressed;
    portEXIT_CRITICAL(&s_state_lock);
}

void app_state_get_touch(app_touch_state_t *out)
{
    if (out == NULL)
    {
        return;
    }

    portENTER_CRITICAL(&s_state_lock);
    *out = s_touch_state;
    portEXIT_CRITICAL(&s_state_lock);
}

bool app_event_send(const app_event_t *evt)
{
    if (s_event_queue == NULL || evt == NULL)
    {
        return false;
    }

    return xQueueSend(s_event_queue, evt, 0) == pdTRUE;
}

bool app_event_receive(app_event_t *evt, uint32_t timeout_ms)
{
    if (s_event_queue == NULL || evt == NULL)
    {
        return false;
    }

    return xQueueReceive(s_event_queue, evt, pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
}

static void touch_service_task(void *arg)
{
    bool last_pressed = false;
    uint16_t last_x = 0;
    uint16_t last_y = 0;

    while (1)
    {
        uint16_t x = 0;
        uint16_t y = 0;
        bool pressed = false;

        if (s_touch_ops != NULL && s_touch_ops->read != NULL)
        {
            pressed = s_touch_ops->read(&x, &y);
        }

        if (pressed)
        {
            last_x = x;
            last_y = y;
        }

        app_state_set_touch(last_x, last_y, pressed);

        if (pressed != last_pressed)
        {
            app_event_t evt = {
                .type = pressed ? APP_EVT_TOUCH_DOWN : APP_EVT_TOUCH_UP,
                .x = last_x,
                .y = last_y,
            };
            app_event_send(&evt);
            last_pressed = pressed;
        }

        vTaskDelay(pdMS_TO_TICKS(TOUCH_READ_PERIOD_MS));
    }
}

void service_init(const bsp_touch_ops_t *touch_ops)
{
    s_touch_ops = touch_ops;
    s_touch_state = (app_touch_state_t){0};
    s_event_queue = xQueueCreate(8, sizeof(app_event_t));
}

void service_start(void)
{
    if (s_event_queue == NULL)
    {
        return;
    }

    BaseType_t ret = xTaskCreate(touch_service_task, "touch_svc",
                                 SERVICE_TASK_STACK_SIZE, NULL,
                                 SERVICE_TASK_PRIORITY, NULL);
    if (ret != pdPASS)
    {
        ESP_LOGE(TAG, "创建触摸服务任务失败");
    }
}
