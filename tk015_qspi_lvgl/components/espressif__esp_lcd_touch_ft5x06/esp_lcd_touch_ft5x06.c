/*
 * SPDX-FileCopyrightText: 2015-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_check.h"
#include "driver/gpio.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch.h"

static const char *TAG = "FT5x06";

/* FT5x06 触摸控制器寄存器定义 */

/* 基本控制寄存器 */
#define FT5x06_DEVICE_MODE      (0x00)  // 设备模式寄存器
#define FT5x06_GESTURE_ID       (0x01)  // 手势ID寄存器
#define FT5x06_TOUCH_POINTS     (0x02)  // 触摸点数寄存器

/* 第1个触摸点坐标寄存器 */
#define FT5x06_TOUCH1_EV_FLAG   (0x03)  // 触摸1事件标志
#define FT5x06_TOUCH1_XH        (0x03)  // 触摸1 X坐标高8位
#define FT5x06_TOUCH1_XL        (0x04)  // 触摸1 X坐标低8位
#define FT5x06_TOUCH1_YH        (0x05)  // 触摸1 Y坐标高8位
#define FT5x06_TOUCH1_YL        (0x06)  // 触摸1 Y坐标低8位

/* 第2个触摸点坐标寄存器 */
#define FT5x06_TOUCH2_EV_FLAG   (0x09)  // 触摸2事件标志
#define FT5x06_TOUCH2_XH        (0x09)  // 触摸2 X坐标高8位
#define FT5x06_TOUCH2_XL        (0x0A)  // 触摸2 X坐标低8位
#define FT5x06_TOUCH2_YH        (0x0B)  // 触摸2 Y坐标高8位
#define FT5x06_TOUCH2_YL        (0x0C)  // 触摸2 Y坐标低8位

/* 第3个触摸点坐标寄存器 */
#define FT5x06_TOUCH3_EV_FLAG   (0x0F)  // 触摸3事件标志
#define FT5x06_TOUCH3_XH        (0x0F)  // 触摸3 X坐标高8位
#define FT5x06_TOUCH3_XL        (0x10)  // 触摸3 X坐标低8位
#define FT5x06_TOUCH3_YH        (0x11)  // 触摸3 Y坐标高8位
#define FT5x06_TOUCH3_YL        (0x12)  // 触摸3 Y坐标低8位

/* 第4个触摸点坐标寄存器 */
#define FT5x06_TOUCH4_EV_FLAG   (0x15)  // 触摸4事件标志
#define FT5x06_TOUCH4_XH        (0x15)  // 触摸4 X坐标高8位
#define FT5x06_TOUCH4_XL        (0x16)  // 触摸4 X坐标低8位
#define FT5x06_TOUCH4_YH        (0x17)  // 触摸4 Y坐标高8位
#define FT5x06_TOUCH4_YL        (0x18)  // 触摸4 Y坐标低8位

/* 第5个触摸点坐标寄存器 */
#define FT5x06_TOUCH5_EV_FLAG   (0x1B)  // 触摸5事件标志
#define FT5x06_TOUCH5_XH        (0x1B)  // 触摸5 X坐标高8位
#define FT5x06_TOUCH5_XL        (0x1C)  // 触摸5 X坐标低8位
#define FT5x06_TOUCH5_YH        (0x1D)  // 触摸5 Y坐标高8位
#define FT5x06_TOUCH5_YL        (0x1E)  // 触摸5 Y坐标低8位

/* 触摸阈值和配置寄存器 */
#define FT5x06_ID_G_THGROUP             (0x80)  // 触摸检测阈值
#define FT5x06_ID_G_THPEAK              (0x81)  // 触摸峰值检测阈值
#define FT5x06_ID_G_THCAL               (0x82)  // 触摸焦点阈值
#define FT5x06_ID_G_THWATER             (0x83)  // 表面有水时的阈值
#define FT5x06_ID_G_THTEMP              (0x84)  // 温度补偿阈值
#define FT5x06_ID_G_THDIFF              (0x85)  // 触摸差异阈值
#define FT5x06_ID_G_CTRL                (0x86)  // 控制寄存器
#define FT5x06_ID_G_TIME_ENTER_MONITOR  (0x87)  // 进入监控状态的延迟时间
#define FT5x06_ID_G_PERIODACTIVE        (0x88)  // 活动状态周期
#define FT5x06_ID_G_PERIODMONITOR       (0x89)  // 监控状态周期

/* 固件和状态寄存器 */
#define FT5x06_ID_G_AUTO_CLB_MODE       (0xA0)  // 自动校准模式
#define FT5x06_ID_G_LIB_VERSION_H       (0xA1)  // 库版本高字节
#define FT5x06_ID_G_LIB_VERSION_L       (0xA2)  // 库版本低字节
#define FT5x06_ID_G_CIPHER              (0xA3)  // 芯片ID
#define FT5x06_ID_G_MODE                (0xA4)  // 工作模式
#define FT5x06_ID_G_PMODE               (0xA5)  // 电源模式
#define FT5x06_ID_G_FIRMID              (0xA6)  // 固件ID
#define FT5x06_ID_G_STATE               (0xA7)  // 设备状态
#define FT5x06_ID_G_FT5201ID            (0xA8)  // 芯片型号ID
#define FT5x06_ID_G_ERR                 (0xA9)  // 错误状态

/*******************************************************************************
* 函数声明
*******************************************************************************/

/* 公共API函数实现 */
static esp_err_t esp_lcd_touch_ft5x06_read_data(esp_lcd_touch_handle_t tp);        // 读取触摸数据
static bool esp_lcd_touch_ft5x06_get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y, uint16_t *strength, uint8_t *point_num, uint8_t max_point_num);  // 获取触摸坐标
static esp_err_t esp_lcd_touch_ft5x06_del(esp_lcd_touch_handle_t tp);               // 删除触摸控制器

/* I2C通信函数 */
static esp_err_t touch_ft5x06_i2c_write(esp_lcd_touch_handle_t tp, uint8_t reg, uint8_t data);  // I2C写操作
static esp_err_t touch_ft5x06_i2c_read(esp_lcd_touch_handle_t tp, uint8_t reg, uint8_t *data, uint8_t len);  // I2C读操作

/* FT5x06初始化函数 */
static esp_err_t touch_ft5x06_init(esp_lcd_touch_handle_t tp);     // 初始化触摸控制器
static esp_err_t touch_ft5x06_reset(esp_lcd_touch_handle_t tp);    // 复位触摸控制器

/*******************************************************************************
* 公共API函数实现
*******************************************************************************/

/**
 * @brief 创建新的FT5x06触摸控制器实例
 * 
 * @param io: LCD面板IO句柄
 * @param config: 触摸配置参数
 * @param out_touch: 输出触摸控制器句柄
 * @return esp_err_t: 执行结果
 */
esp_err_t esp_lcd_touch_new_i2c_ft5x06(const esp_lcd_panel_io_handle_t io, const esp_lcd_touch_config_t *config, esp_lcd_touch_handle_t *out_touch)
{
    esp_err_t ret = ESP_OK;

    // 参数检查
    assert(config != NULL);
    assert(out_touch != NULL);

    /* 准备主结构体 */
    esp_lcd_touch_handle_t esp_lcd_touch_ft5x06 = heap_caps_calloc(1, sizeof(esp_lcd_touch_t), MALLOC_CAP_DEFAULT);
    ESP_GOTO_ON_FALSE(esp_lcd_touch_ft5x06, ESP_ERR_NO_MEM, err, TAG, "no mem for FT5x06 controller");

    /* 设置通信接口 */
    esp_lcd_touch_ft5x06->io = io;

    /* 设置回调函数 */
    esp_lcd_touch_ft5x06->read_data = esp_lcd_touch_ft5x06_read_data;  // 读取数据回调
    esp_lcd_touch_ft5x06->get_xy = esp_lcd_touch_ft5x06_get_xy;        // 获取坐标回调
    esp_lcd_touch_ft5x06->del = esp_lcd_touch_ft5x06_del;              // 删除回调

    /* 初始化互斥锁 */
    esp_lcd_touch_ft5x06->data.lock.owner = portMUX_FREE_VAL;

    /* 保存配置参数 */
    memcpy(&esp_lcd_touch_ft5x06->config, config, sizeof(esp_lcd_touch_config_t));

    /* 配置触摸中断引脚 */
    if (esp_lcd_touch_ft5x06->config.int_gpio_num != GPIO_NUM_NC) {
        const gpio_config_t int_gpio_config = {
            .mode = GPIO_MODE_INPUT,
            .intr_type = (esp_lcd_touch_ft5x06->config.levels.interrupt ? GPIO_INTR_POSEDGE : GPIO_INTR_NEGEDGE),
            .pin_bit_mask = BIT64(esp_lcd_touch_ft5x06->config.int_gpio_num)
        };
        ret = gpio_config(&int_gpio_config);
        ESP_GOTO_ON_ERROR(ret, err, TAG, "GPIO config failed");

        /* 注册中断回调函数 */
        if (esp_lcd_touch_ft5x06->config.interrupt_callback) {
            esp_lcd_touch_register_interrupt_callback(esp_lcd_touch_ft5x06, esp_lcd_touch_ft5x06->config.interrupt_callback);
        }
    }

    /* 配置触摸控制器复位引脚 */
    if (esp_lcd_touch_ft5x06->config.rst_gpio_num != GPIO_NUM_NC) {
        const gpio_config_t rst_gpio_config = {
            .mode = GPIO_MODE_OUTPUT,
            .pin_bit_mask = BIT64(esp_lcd_touch_ft5x06->config.rst_gpio_num)
        };
        ret = gpio_config(&rst_gpio_config);
        ESP_GOTO_ON_ERROR(ret, err, TAG, "GPIO config failed");
    }

    /* 复位触摸控制器 */
    ret = touch_ft5x06_reset(esp_lcd_touch_ft5x06);
    ESP_GOTO_ON_ERROR(ret, err, TAG, "FT5x06 reset failed");

    /* 初始化触摸控制器 */
    ret = touch_ft5x06_init(esp_lcd_touch_ft5x06);
    ESP_GOTO_ON_ERROR(ret, err, TAG, "FT5x06 init failed");

    // 返回触摸控制器句柄
    *out_touch = esp_lcd_touch_ft5x06;

err:
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error (0x%x)! Touch controller FT5x06 initialization failed!", ret);
        if (esp_lcd_touch_ft5x06) {
            esp_lcd_touch_ft5x06_del(esp_lcd_touch_ft5x06);
        }
    }

    return ret;
}

/**
 * @brief 读取触摸控制器数据
 * 
 * @param tp: 触摸控制器句柄
 * @return esp_err_t: 执行结果
 */
static esp_err_t esp_lcd_touch_ft5x06_read_data(esp_lcd_touch_handle_t tp)
{
    esp_err_t err;
    uint8_t data[30];  // 数据缓冲区
    uint8_t points;    // 触摸点数
    size_t i = 0;

    assert(tp != NULL);

    // 读取触摸点数寄存器
    err = touch_ft5x06_i2c_read(tp, FT5x06_TOUCH_POINTS, &points, 1);
    ESP_RETURN_ON_ERROR(err, TAG, "I2C read error!");

    // 检查触摸点数是否有效
    if (points > 5 || points == 0) {
        return ESP_OK;  // 无效点数，直接返回
    }

    /* 限制触摸点数不超过配置的最大值 */
    points = (points > CONFIG_ESP_LCD_TOUCH_MAX_POINTS ? CONFIG_ESP_LCD_TOUCH_MAX_POINTS : points);

    // 读取所有触摸点的坐标数据（每个点6字节）
    err = touch_ft5x06_i2c_read(tp, FT5x06_TOUCH1_XH, data, 6 * points);
    ESP_RETURN_ON_ERROR(err, TAG, "I2C read error!");

    // 进入临界区保护数据
    portENTER_CRITICAL(&tp->data.lock);

    /* 保存触摸点数 */
    tp->data.points = points;

    /* 解析所有触摸点坐标 */
    for (i = 0; i < points; i++) {
        // 解析X坐标：高4位 + 低8位
        tp->data.coords[i].x = (((uint16_t)data[(i * 6) + 0] & 0x0f) << 8) + data[(i * 6) + 1];
        // 解析Y坐标：高4位 + 低8位
        tp->data.coords[i].y = (((uint16_t)data[(i * 6) + 2] & 0x0f) << 8) + data[(i * 6) + 3];
        
        ESP_LOGD(TAG, "Touch point %d: x=%d, y=%d", i, tp->data.coords[i].x, tp->data.coords[i].y);


    }


    portEXIT_CRITICAL(&tp->data.lock);

    return ESP_OK;
}

/**
 * @brief 获取触摸坐标数据
 * 
 * @param tp: 触摸控制器句柄
 * @param x: 输出X坐标数组
 * @param y: 输出Y坐标数组
 * @param strength: 输出触摸强度数组（可为NULL）
 * @param point_num: 输出实际触摸点数
 * @param max_point_num: 最大支持的触摸点数
 * @return bool: 是否有触摸（true=有触摸，false=无触摸）
 */
static bool esp_lcd_touch_ft5x06_get_xy(esp_lcd_touch_handle_t tp, uint16_t *x, uint16_t *y, uint16_t *strength, uint8_t *point_num, uint8_t max_point_num) 
 { 
     // 参数有效性检查
     assert(tp != NULL); 
     assert(x != NULL); 
     assert(y != NULL); 
     assert(point_num != NULL); 
     assert(max_point_num > 0); 

     // 进入临界区保护共享数据
     portENTER_CRITICAL(&tp->data.lock); 

     /* 计算实际输出的触摸点数（不超过最大值） */ 
     *point_num = (tp->data.points > max_point_num ? max_point_num : tp->data.points); 

     /* 复制坐标数据到输出数组 */ 
     for (size_t i = 0; i < *point_num; i++) { 
         x[i] = tp->data.coords[i].x;     // 复制X坐标
         y[i] = tp->data.coords[i].y;     // 复制Y坐标

         ESP_LOGD(TAG, "Touch point %d: x=%d, y=%d", i, tp->data.coords[i].x, tp->data.coords[i].y);

         // 如果strength指针不为空，复制触摸强度数据
         if (strength) { 
             strength[i] = tp->data.coords[i].strength; 
         } 
     } 

     /* 使触摸数据无效（已读取，清空数据） */ 
     tp->data.points = 0; 

     // 退出临界区
     portEXIT_CRITICAL(&tp->data.lock); 

     // 返回是否有触摸（触摸点数大于0表示有触摸）
     return (*point_num > 0); 
 }

/**
 * @brief 删除触摸控制器实例并释放资源
 * 
 * @param tp: 触摸控制器句柄
 * @return esp_err_t: 执行结果
 */
static esp_err_t esp_lcd_touch_ft5x06_del(esp_lcd_touch_handle_t tp)
{
    assert(tp != NULL);

    /* 复位中断GPIO引脚设置 */ 
    if (tp->config.int_gpio_num != GPIO_NUM_NC) {
        gpio_reset_pin(tp->config.int_gpio_num);  // 复位GPIO引脚
        if (tp->config.interrupt_callback) {
            gpio_isr_handler_remove(tp->config.int_gpio_num);  // 移除中断处理程序
        }
    }

    /* 复位复位GPIO引脚设置 */ 
    if (tp->config.rst_gpio_num != GPIO_NUM_NC) {
        gpio_reset_pin(tp->config.rst_gpio_num);  // 复位GPIO引脚
    }

    // 释放触摸控制器结构体内存
    free(tp);

    return ESP_OK;
}

/*******************************************************************************
 * 私有API函数实现
 *******************************************************************************/

 /**
 * @brief 初始化FT5x06触摸控制器
 * 
 * @param tp: 触摸控制器句柄
 * @return esp_err_t: 执行结果
 */
 static esp_err_t touch_ft5x06_init(esp_lcd_touch_handle_t tp)
 {
     esp_err_t ret = ESP_OK;

     // 设置有效触摸检测阈值（值越小越敏感）
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_THGROUP, 50);

     // 设置有效触摸峰值检测阈值
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_THPEAK, 60);

     // 设置触摸焦点阈值
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_THCAL, 16);

     // 设置表面有水时的阈值
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_THWATER, 60);

     // 设置温度补偿阈值
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_THTEMP, 10);

     // 设置触摸差异阈值
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_THDIFF, 20);

     // 设置进入监控状态的延迟时间（秒）
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_TIME_ENTER_MONITOR, 2);

     // 设置活动状态周期（毫秒）
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_PERIODACTIVE, 12);

     // 设置在监控状态下进入空闲状态的定时器（毫秒）
     ret |= touch_ft5x06_i2c_write(tp, FT5x06_ID_G_PERIODMONITOR, 40);

     return ret;
 }

/**
 * @brief 复位FT5x06触摸控制器
 * 
 * @param tp: 触摸控制器句柄
 * @return esp_err_t: 执行结果
 */
 static esp_err_t touch_ft5x06_reset(esp_lcd_touch_handle_t tp)
 {
     assert(tp != NULL);

     // 如果复位引脚已配置，执行硬件复位
     if (tp->config.rst_gpio_num != GPIO_NUM_NC) {
         // 设置复位电平（保持10ms）
         ESP_RETURN_ON_ERROR(gpio_set_level(tp->config.rst_gpio_num, tp->config.levels.reset), TAG, "GPIO set level error!");
         vTaskDelay(pdMS_TO_TICKS(10));
         
         // 取消复位电平（保持10ms）
         ESP_RETURN_ON_ERROR(gpio_set_level(tp->config.rst_gpio_num, !tp->config.levels.reset), TAG, "GPIO set level error!");
         vTaskDelay(pdMS_TO_TICKS(10));
     }

     return ESP_OK;
 }

/**
 * @brief I2C写操作 - 向指定寄存器写入数据
 * 
 * @param tp: 触摸控制器句柄
 * @param reg: 目标寄存器地址
 * @param data: 要写入的数据
 * @return esp_err_t: 执行结果
 */
 static esp_err_t touch_ft5x06_i2c_write(esp_lcd_touch_handle_t tp, uint8_t reg, uint8_t data)
 {
     assert(tp != NULL);

     // *INDENT-OFF*
     /* 通过LCD面板IO发送参数（I2C写操作） */
     return esp_lcd_panel_io_tx_param(tp->io, reg, (uint8_t[]){data}, 1);
     // *INDENT-ON*
 }

/**
 * @brief I2C读操作 - 从指定寄存器读取数据
 * 
 * @param tp: 触摸控制器句柄
 * @param reg: 源寄存器地址
 * @param data: 数据缓冲区
 * @param len: 要读取的数据长度
 * @return esp_err_t: 执行结果
 */
 static esp_err_t touch_ft5x06_i2c_read(esp_lcd_touch_handle_t tp, uint8_t reg, uint8_t *data, uint8_t len)
 {
     assert(tp != NULL);
     assert(data != NULL);

     /* 通过LCD面板IO接收参数（I2C读操作） */
     return esp_lcd_panel_io_rx_param(tp->io, reg, data, len);
 }