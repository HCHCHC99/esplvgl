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

#include <math.h>

#define TAG "SERVICE"

#define TOUCH_ZOOM_DEFAULT  (256)   /* 1.0x */
#define TOUCH_ZOOM_MIN      (192)   /* 0.75x */
#define TOUCH_ZOOM_MAX      (384)   /* 1.5x */

#define PINCH_MIN_FRAMES    (2)
#define PINCH_MIN_MS        (80)
#define PINCH_MIN_MOVE      (15)
#define PINCH_TAP_MAX_MS    (250)
#define PINCH_TAP_MAX_MOVE  (15)

static portMUX_TYPE s_state_lock = portMUX_INITIALIZER_UNLOCKED;
static app_touch_state_t s_touch_state = {0};

static QueueHandle_t s_event_queue = NULL;
static const bsp_touch_ops_t *s_touch_ops = NULL;

void app_state_set_touch(const app_touch_state_t *state)
{
    if (state == NULL)
    {
        return;
    }

    portENTER_CRITICAL(&s_state_lock);
    s_touch_state = *state;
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

static uint32_t touch_distance(uint16_t x1, uint16_t y1, uint16_t x2, uint16_t y2)
{
    int32_t dx = (int32_t)x2 - (int32_t)x1;
    int32_t dy = (int32_t)y2 - (int32_t)y1;

    return (uint32_t)sqrtf((float)(dx * dx + dy * dy));
}

static void touch_service_task(void *arg)
{
    bool last_pressed = false;
    uint16_t last_x = 0;
    uint16_t last_y = 0;

    uint16_t zoom = TOUCH_ZOOM_DEFAULT;
    bool pinching = false;
    uint8_t pinch_frames = 0;
    uint32_t pinch_start_dist = 1;
    uint32_t pinch_last_dist = 1;
    uint16_t pinch_start_zoom = TOUCH_ZOOM_DEFAULT;
    TickType_t pinch_start_tick = 0;

    while (1)
    {
        uint16_t x = 0;
        uint16_t y = 0;
        uint16_t x2 = 0;
        uint16_t y2 = 0;
        uint8_t points = 0;
        bool pressed = false;

        if (s_touch_ops != NULL && s_touch_ops->read != NULL)
        {
            s_touch_ops->read(&x, &y, &x2, &y2, &points);
        }

        if (points >= 2)
        {
            uint32_t dist = touch_distance(x, y, x2, y2);

            if (!pinching)
            {
                pinching = true;
                pinch_frames = 1;
                pinch_start_dist = (dist > 0) ? dist : 1;
                pinch_last_dist = pinch_start_dist;
                pinch_start_zoom = zoom;
                pinch_start_tick = xTaskGetTickCount();
            }
            else
            {
                pinch_frames++;
                pinch_last_dist = dist;
            }

            /* 双指期间不产生单指点击/拖动 */
            pressed = false;
        }
        else
        {
            if (pinching)
            {
                uint32_t dur_ms = (uint32_t)(xTaskGetTickCount() - pinch_start_tick) * portTICK_PERIOD_MS;
                uint32_t move = (pinch_last_dist > pinch_start_dist)
                                    ? (pinch_last_dist - pinch_start_dist)
                                    : (pinch_start_dist - pinch_last_dist);

                pinching = false;

                if (pinch_frames >= PINCH_MIN_FRAMES &&
                    dur_ms >= PINCH_MIN_MS &&
                    move >= PINCH_MIN_MOVE)
                {
                    /* 手势结束后只应用一次缩放，避免连续全屏重绘 */
                    int32_t z = (int32_t)pinch_start_zoom * (int32_t)pinch_last_dist / (int32_t)pinch_start_dist;

                    if (z < TOUCH_ZOOM_MIN)
                    {
                        z = TOUCH_ZOOM_MIN;
                    }
                    if (z > TOUCH_ZOOM_MAX)
                    {
                        z = TOUCH_ZOOM_MAX;
                    }
                    zoom = (uint16_t)z;
                    ESP_LOGI(TAG, "PINCH zoom=%u", (unsigned)zoom);
                }
                else if (dur_ms <= PINCH_TAP_MAX_MS && move <= PINCH_TAP_MAX_MOVE)
                {
                    /* 双指快速点按 -> 复位 1.0x */
                    zoom = TOUCH_ZOOM_DEFAULT;
                    ESP_LOGI(TAG, "PINCH tap, reset zoom");
                }
            }

            if (points == 1)
            {
                pressed = true;
                last_x = x;
                last_y = y;
            }
        }

        app_touch_state_t state = {
            .x = last_x,
            .y = last_y,
            .x2 = x2,
            .y2 = y2,
            .points = points,
            .zoom = zoom,
            .pressed = pressed,
        };
        app_state_set_touch(&state);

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
