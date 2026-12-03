/**
 ****************************************************************************************************
 * @file        ble_service.c
 * @brief       BLE 中间层：原始 BLE 事件 -> 业务事件；快捷回复 -> BLE Notify
 ****************************************************************************************************
 */

#include "ble_service.h"

#include <string.h>

#include "app_iface.h"
#include "ble_iface.h"
#include "esp_err.h"
#include "esp_log.h"

#define TAG "BLE_SVC"
#define BLE_LINE_MAX_LEN    (512)

static const ble_ops_t *s_ops = NULL;
static char s_line[BLE_LINE_MAX_LEN];
static size_t s_line_len = 0;

static void ble_line_flush(void)
{
    if (s_line_len == 0)
    {
        return;
    }

    size_t len = s_line_len;
    if (len > 0 && s_line[len - 1] == '\r')
    {
        len--;
    }

    if (len > 0)
    {
        app_event_t evt = {0};
        evt.type = APP_EVT_BLE_DATA;
        evt.len = len > APP_MSG_MAX_LEN ? APP_MSG_MAX_LEN : (uint16_t)len;
        memcpy(evt.data, s_line, evt.len);
        app_event_send(&evt);
    }

    s_line_len = 0;
}

static void ble_raw_cb(const ble_raw_event_t *raw)
{
    app_event_t evt = {0};

    if (raw == NULL)
    {
        return;
    }

    switch (raw->type)
    {
    case BLE_RAW_CONNECTED:
        evt.type = APP_EVT_BLE_CONNECTED;
        break;

    case BLE_RAW_DISCONNECTED:
        evt.type = APP_EVT_BLE_DISCONNECTED;
        break;

    case BLE_RAW_DATA:
        for (uint16_t i = 0; i < raw->len; i++)
        {
            char c = (char)raw->data[i];

            if (c == '\n')
            {
                ble_line_flush();
            }
            else if (s_line_len < (BLE_LINE_MAX_LEN - 1))
            {
                s_line[s_line_len++] = c;
            }
            else
            {
                /* 超长丢弃，等待下一个换行重新同步 */
                s_line_len = 0;
            }
        }

        /* 兼容不带换行的调试助手：完整 JSON 或普通文本单包直接处理 */
        if (s_line_len > 1 && s_line[0] == '{' && s_line[s_line_len - 1] == '}')
        {
            ble_line_flush();
        }
        else if (s_line_len > 0 && s_line[0] != '{')
        {
            ble_line_flush();
        }
        return;

    default:
        return;
    }

    app_event_send(&evt);
}

void ble_service_init(const ble_ops_t *ops)
{
    s_ops = ops;

    if (ops == NULL || ops->init == NULL)
    {
        ESP_LOGE(TAG, "BLE ops 无效");
        return;
    }

    esp_err_t ret = ops->init(ble_raw_cb);
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "BLE 初始化失败: %s", esp_err_to_name(ret));
    }
}

bool app_ble_send_text(const char *text)
{
    if (s_ops == NULL || s_ops->send == NULL || text == NULL)
    {
        return false;
    }

    size_t len = strlen(text);
    if (len == 0)
    {
        return false;
    }
    if (len > BLE_RAW_MAX_LEN)
    {
        len = BLE_RAW_MAX_LEN;
    }

    if (!s_ops->send((const uint8_t *)text, (uint16_t)len))
    {
        ESP_LOGW(TAG, "BLE 发送失败");
        return false;
    }

    return true;
}
