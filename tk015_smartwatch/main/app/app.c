/**
 ****************************************************************************************************
 * @file        app.c
 * @brief       业务层：初始化 UI，消费低频触摸事件
 ****************************************************************************************************
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_iface.h"
#include "app.h"
#include "config.h"

#include "lvgl.h"
#include "smartwatch_ui.h"
#include "esp_lvgl_port.h"
#include "esp_log.h"
#include "cJSON.h"

#define TAG "APP"

static void ble_data_to_text(const uint8_t *data, uint16_t len, char *out, size_t out_size)
{
    bool printable = (len > 0);

    if (out_size == 0)
    {
        return;
    }

    for (uint16_t i = 0; i < len; i++)
    {
        if ((data[i] < 0x20 && data[i] != '\r' && data[i] != '\n' && data[i] != '\t') ||
            data[i] > 0x7E)
        {
            printable = false;
            break;
        }
    }

    if (printable)
    {
        size_t n = len < (out_size - 1) ? len : (out_size - 1);
        memcpy(out, data, n);
        out[n] = '\0';
        return;
    }

    size_t pos = 0;
    int n = snprintf(out, out_size, "HEX:");
    if (n > 0)
    {
        pos = (size_t)n;
    }

    for (uint16_t i = 0; i < len && pos + 4 < out_size; i++)
    {
        n = snprintf(out + pos, out_size - pos, " %02X", data[i]);
        if (n <= 0)
        {
            break;
        }
        pos += (size_t)n;
    }
}

static uint32_t json_u32(cJSON *root, const char *key)
{
    cJSON *v = cJSON_GetObjectItemCaseSensitive(root, key);

    if (cJSON_IsNumber(v))
    {
        return (uint32_t)v->valuedouble;
    }
    if (cJSON_IsString(v))
    {
        return (uint32_t)strtoul(v->valuestring, NULL, 10);
    }

    return 0;
}

static const char *json_str(cJSON *root, const char *key)
{
    cJSON *v = cJSON_GetObjectItemCaseSensitive(root, key);
    return cJSON_IsString(v) ? v->valuestring : "";
}

static void handle_ble_line(const char *line)
{
    cJSON *root = cJSON_Parse(line);

    if (root == NULL)
    {
        static char raw[APP_MSG_MAX_LEN * 3 + 8];
        ble_data_to_text((const uint8_t *)line, (uint16_t)strlen(line), raw, sizeof(raw));
        ESP_LOGW(TAG, "未知 BLE 数据: %s", raw);
        return;
    }

    const char *t = json_str(root, "t");

    if (strcmp(t, "conv") == 0)
    {
        smartwatch_ui_handle_conv(json_str(root, "id"),
                                  json_str(root, "name"),
                                  json_str(root, "last"),
                                  (uint16_t)json_u32(root, "unread"),
                                  json_u32(root, "ts"));
    }
    else if (strcmp(t, "msg") == 0 || strcmp(t, "hist_msg") == 0)
    {
        bool history = (strcmp(t, "hist_msg") == 0);

        ESP_LOGI(TAG, "%s conv=%s from=%s text=%s",
                 history ? "HIST" : "MSG",
                 json_str(root, "conv"),
                 json_str(root, "from"),
                 json_str(root, "text"));

        smartwatch_ui_handle_msg(json_str(root, "id"),
                                 json_str(root, "conv"),
                                 json_str(root, "from"),
                                 json_str(root, "text"),
                                 json_u32(root, "ts"),
                                 history);
    }
    else if (strcmp(t, "sync_end") == 0)
    {
        smartwatch_ui_handle_sync_end(json_u32(root, "last_id"));
    }
    else if (strcmp(t, "hist_end") == 0)
    {
        smartwatch_ui_handle_hist_end();
    }
    else if (strcmp(t, "hint") == 0)
    {
        smartwatch_ui_handle_hint();
    }
    else if (strcmp(t, "reply") == 0)
    {
        ESP_LOGI(TAG, "手机回复: %s", json_str(root, "text"));
    }
    else
    {
        ESP_LOGW(TAG, "未处理 BLE 类型: %s", t);
    }

    cJSON_Delete(root);
}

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

            case APP_EVT_BLE_CONNECTED:
                lvgl_port_lock(0);
                smartwatch_ui_set_ble_status(true);
                smartwatch_ui_ble_log("BLE", "CONNECTED");
                lvgl_port_unlock();
                ESP_LOGI(TAG, "BLE 已连接");
                break;

            case APP_EVT_BLE_DISCONNECTED:
                lvgl_port_lock(0);
                smartwatch_ui_set_ble_status(false);
                smartwatch_ui_ble_log("BLE", "DISCONNECTED");
                lvgl_port_unlock();
                ESP_LOGI(TAG, "BLE 已断开");
                break;

            case APP_EVT_BLE_DATA:
            {
                static char ui_rx_text[APP_MSG_MAX_LEN * 3 + 16];
                char line[APP_MSG_MAX_LEN + 1];
                char prefix[16];
                uint16_t len = evt.len > APP_MSG_MAX_LEN ? APP_MSG_MAX_LEN : evt.len;

                memcpy(line, evt.data, len);
                line[len] = '\0';

                ESP_LOGI(TAG, "BLE 数据 len=%u: %s", len, line);

                /* 屏幕日志用可打印文本或 HEX，避免中文/二进制显示为空 */
                ble_data_to_text((const uint8_t *)line, len, ui_rx_text, sizeof(ui_rx_text));
                snprintf(prefix, sizeof(prefix), "RX %u:", (unsigned)len);

                lvgl_port_lock(0);
                smartwatch_ui_ble_log(prefix, ui_rx_text);
                handle_ble_line(line);
                lvgl_port_unlock();
                break;
            }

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
