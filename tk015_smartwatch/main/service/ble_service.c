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

static const ble_ops_t *s_ops = NULL;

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
        evt.type = APP_EVT_BLE_DATA;
        evt.len = raw->len > APP_MSG_MAX_LEN ? APP_MSG_MAX_LEN : raw->len;
        memcpy(evt.data, raw->data, evt.len);
        break;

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

void app_ble_send_text(const char *text)
{
    if (s_ops == NULL || s_ops->send == NULL || text == NULL)
    {
        return;
    }

    size_t len = strlen(text);
    if (len == 0)
    {
        return;
    }
    if (len > BLE_RAW_MAX_LEN)
    {
        len = BLE_RAW_MAX_LEN;
    }

    if (!s_ops->send((const uint8_t *)text, (uint16_t)len))
    {
        ESP_LOGW(TAG, "BLE 发送失败");
    }
}
