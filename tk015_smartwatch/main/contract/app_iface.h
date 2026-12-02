/**
 ****************************************************************************************************
 * @file        app_iface.h
 * @brief       业务层契约：触摸事件、BLE 事件、共享状态
 ****************************************************************************************************
 */

#ifndef APP_IFACE_H
#define APP_IFACE_H

#include <stdbool.h>
#include <stdint.h>

#define APP_MSG_MAX_LEN     (192)

typedef enum
{
    APP_EVT_NONE = 0,
    APP_EVT_TOUCH_DOWN,
    APP_EVT_TOUCH_UP,
    APP_EVT_BLE_CONNECTED,
    APP_EVT_BLE_DISCONNECTED,
    APP_EVT_BLE_DATA,
} app_event_type_t;

typedef struct
{
    app_event_type_t type;
    uint16_t x;
    uint16_t y;
    uint16_t len;
    uint8_t data[APP_MSG_MAX_LEN];
} app_event_t;

typedef struct
{
    uint16_t x;
    uint16_t y;
    bool pressed;
} app_touch_state_t;

/* 共享触摸状态：service 写，port/app 读 */
void app_state_set_touch(uint16_t x, uint16_t y, bool pressed);
void app_state_get_touch(app_touch_state_t *out);

/* 事件队列：service 发，app 收 */
bool app_event_send(const app_event_t *evt);
bool app_event_receive(app_event_t *evt, uint32_t timeout_ms);

/* 快捷回复：app 调用，service 通过 BLE 发回手机 */
void app_ble_send_text(const char *text);

#endif
