/**
 ****************************************************************************************************
 * @file        config.h
 * @brief       全局可调参数（所有层共享的配置，不属于任何业务模块）
 ****************************************************************************************************
 */

#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include "driver/gpio.h"

/* ---------------------- LCD QSPI ---------------------- */
#define LCD_H_RES               (360)
#define LCD_V_RES               (360)
#define LCD_BIT_PER_PIXEL       (16)

#define LCD_PIN_CS              (GPIO_NUM_16)
#define LCD_PIN_PCLK            (GPIO_NUM_6)
#define LCD_PIN_DATA0           (GPIO_NUM_15)
#define LCD_PIN_DATA1           (GPIO_NUM_7)
#define LCD_PIN_DATA2           (GPIO_NUM_11)
#define LCD_PIN_DATA3           (GPIO_NUM_12)
#define LCD_PIN_RST             (GPIO_NUM_NC)

/* QSPI 时钟: 40MHz; ST77916 手册上限 50MHz */
#define LCD_QSPI_CLOCK_HZ       (40 * 1000 * 1000)

/* LVGL 显示缓冲与方向 */
#define LCD_BUFFER_LINES        (40)
#define LCD_DOUBLE_BUFFER       (1)
#define LCD_SWAP_BYTES          (1)
#define LCD_SWAP_XY             (0)
#define LCD_MIRROR_X            (1)
#define LCD_MIRROR_Y            (1)

/* BLE GATT 服务 */
#define BLE_DEVICE_NAME         "ESP Watch"
#define BLE_SVC_UUID            (0xFFE0)
#define BLE_CHR_UUID            (0xFFE1)

/* 显示刷新周期在 sdkconfig 的 CONFIG_LV_DEF_REFR_PERIOD 修改(当前 16ms) */

/* ---------------------- 触摸 CST820 ---------------------- */
#define TOUCH_I2C_PORT          (1)
#define TOUCH_I2C_SCL           (GPIO_NUM_5)
#define TOUCH_I2C_SDA           (GPIO_NUM_4)
#define TOUCH_I2C_CLK_HZ        (400000)

/* CST820 刷新率 >100Hz, 10ms 接近传感器更新周期 */
#define TOUCH_READ_PERIOD_MS    (10)

/* ---------------------- LVGL 任务 ---------------------- */
#define LVGL_TASK_PRIORITY      (4)
#define LVGL_TASK_STACK_SIZE    (8196)
#define LVGL_TASK_AFFINITY      (-1)
#define LVGL_TASK_MAX_SLEEP_MS  (500)
#define LVGL_TICK_PERIOD_MS     (5)

/* ---------------------- 中间层 / 业务层任务 ---------------------- */
#define SERVICE_TASK_PRIORITY   (5)
#define SERVICE_TASK_STACK_SIZE (2560)
#define APP_TASK_PRIORITY       (3)
#define APP_TASK_STACK_SIZE     (3072)

#endif
