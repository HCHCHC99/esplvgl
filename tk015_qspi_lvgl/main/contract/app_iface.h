/**
 ****************************************************************************************************
 * @file        app_iface.h
 * @brief       业务层契约：事件与共享触摸状态，不包含驱动/LVGL 头文件
 ****************************************************************************************************
 */

#ifndef APP_IFACE_H
#define APP_IFACE_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    APP_EVT_NONE = 0,
    APP_EVT_TOUCH_DOWN,
    APP_EVT_TOUCH_UP,
} app_event_type_t;

typedef struct
{
    app_event_type_t type;
    uint16_t x;
    uint16_t y;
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

#endif
