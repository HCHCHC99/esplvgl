/**
 ****************************************************************************************************
 * @file        ble_iface.h
 * @brief       BLE 驱动层契约：原始连接/数据事件和发送接口
 ****************************************************************************************************
 */

#ifndef BLE_IFACE_H
#define BLE_IFACE_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define BLE_RAW_MAX_LEN     (192)

typedef enum
{
    BLE_RAW_CONNECTED = 0,
    BLE_RAW_DISCONNECTED,
    BLE_RAW_DATA,
} ble_raw_event_type_t;

typedef struct
{
    ble_raw_event_type_t type;
    uint16_t len;
    uint8_t data[BLE_RAW_MAX_LEN];
} ble_raw_event_t;

typedef void (*ble_raw_cb_t)(const ble_raw_event_t *evt);

typedef struct
{
    esp_err_t (*init)(ble_raw_cb_t cb);
    bool (*send)(const uint8_t *data, uint16_t len);
} ble_ops_t;

#endif
