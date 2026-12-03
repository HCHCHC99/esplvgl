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

#define APP_MSG_MAX_LEN     (256)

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
    uint16_t x;         /* 第一个触摸点（单指时为唯一触点） */
    uint16_t y;
    uint16_t x2;        /* 第二个触摸点，仅在 points >= 2 时有效 */
    uint16_t y2;
    uint8_t points;     /* 当前触摸点数 0/1/2 */
    uint16_t zoom;      /* 缩放比例，256 = 1.0x */
    bool pressed;       /* 单指按下；双指手势期间为 false */
} app_touch_state_t;

/* 共享触摸状态：service 写，port/app 读 */
void app_state_set_touch(const app_touch_state_t *state);
void app_state_get_touch(app_touch_state_t *out);

/* 事件队列：service 发，app 收 */
bool app_event_send(const app_event_t *evt);
bool app_event_receive(app_event_t *evt, uint32_t timeout_ms);

/* 快捷回复：app 调用，service 通过 BLE 发回手机；返回是否成功交给 BLE */
bool app_ble_send_text(const char *text);

#endif
