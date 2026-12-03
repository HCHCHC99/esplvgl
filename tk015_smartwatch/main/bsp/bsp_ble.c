/**
 ****************************************************************************************************
 * @file        bsp_ble.c
 * @brief       基于官方 ESP-BLE-UART (NUS) 组件的 BLE 驱动层
 ****************************************************************************************************
 */

#include "config.h"
#include "bsp_ble.h"

#include <string.h>

#include "esp_log.h"
#include "ble_uart.h"

#define TAG "BSP_BLE"

static ble_raw_cb_t s_raw_cb = NULL;

static void ble_uart_on_rx(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0)
    {
        return;
    }

    ble_raw_event_t evt = {0};
    evt.type = BLE_RAW_DATA;
    evt.len = len > BLE_RAW_MAX_LEN ? BLE_RAW_MAX_LEN : (uint16_t)len;
    memcpy(evt.data, data, evt.len);

    ESP_LOGI(TAG, "收到手机数据, len=%u", evt.len);

    if (s_raw_cb != NULL)
    {
        s_raw_cb(&evt);
    }
}

static void ble_uart_on_event(const ble_uart_evt_t *e)
{
    if (e == NULL)
    {
        return;
    }

    switch (e->id)
    {
    case BLE_UART_EVT_CONNECTED:
        ESP_LOGI(TAG, "手机已连接");
        if (s_raw_cb != NULL)
        {
            ble_raw_event_t evt = {.type = BLE_RAW_CONNECTED};
            s_raw_cb(&evt);
        }
        break;

    case BLE_UART_EVT_DISCONNECTED:
        ESP_LOGI(TAG, "手机已断开");
        if (s_raw_cb != NULL)
        {
            ble_raw_event_t evt = {.type = BLE_RAW_DISCONNECTED};
            s_raw_cb(&evt);
        }
        break;

    case BLE_UART_EVT_SUBSCRIBED:
        ESP_LOGI(TAG, "TX 通知%s", e->subscribed.subscribed ? "已订阅" : "已取消");
        break;

    default:
        break;
    }
}

static esp_err_t bsp_ble_init(ble_raw_cb_t cb)
{
    s_raw_cb = cb;

    int rc = ble_uart_install(&(ble_uart_config_t) {
        .encrypted = false,
        .device_name = BLE_DEVICE_NAME,
        .ble_uart_on_rx = ble_uart_on_rx,
        .on_event = ble_uart_on_event,
    });

    if (rc != BLE_UART_OK)
    {
        ESP_LOGE(TAG, "ble_uart_install failed: %d", rc);
        return ESP_FAIL;
    }

    rc = ble_uart_open();
    if (rc != BLE_UART_OK)
    {
        ESP_LOGE(TAG, "ble_uart_open failed: %d", rc);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "BLE UART 已启动, 设备名: %s", BLE_DEVICE_NAME);
    return ESP_OK;
}

static bool bsp_ble_send(const uint8_t *data, uint16_t len)
{
    if (data == NULL || len == 0)
    {
        return false;
    }

    if (!ble_uart_is_subscribed())
    {
        ESP_LOGW(TAG, "手机未订阅 TX 通知, 无法回发");
        return false;
    }

    return ble_uart_tx(data, len) == BLE_UART_OK;
}

static const ble_ops_t s_ops = {
    .init = bsp_ble_init,
    .send = bsp_ble_send,
};

const ble_ops_t *bsp_ble_get_ops(void)
{
    return &s_ops;
}
