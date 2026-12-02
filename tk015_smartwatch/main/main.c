/**
 ****************************************************************************************************
 * @file        main.c
 * @brief       组合根：只负责初始化顺序和模块接线
 ****************************************************************************************************
 */

#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_err.h"
#include "esp_system.h"
#include "esp_log.h"

#include "bsp_display.h"
#include "bsp_touch.h"
#include "bsp_ble.h"
#include "service.h"
#include "ble_service.h"
#include "lvgl_port_disp.h"
#include "lvgl_port_indev.h"
#include "app.h"

static const char *TAG = "MAIN";

void app_main(void)
{
    esp_err_t ret;

    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "==== tk015 QSPI LVGL 启动 ====");

    /* 驱动层 */
    ESP_ERROR_CHECK(bsp_display_init());

    esp_err_t touch_ret = bsp_touch_init();
    if (touch_ret != ESP_OK)
    {
        ESP_LOGE(TAG, "触摸初始化失败(%s), 继续显示", esp_err_to_name(touch_ret));
    }

    /* 中间层 */
    service_init(bsp_touch_get_ops());
    service_start();

    /* BLE 服务: 手机写 FFE1, 手表 Notify 回复 */
    ESP_LOGI(TAG, "初始化 BLE 服务");
    ble_service_init(bsp_ble_get_ops());

    /* LVGL 端口层 */
    ESP_ERROR_CHECK(lvgl_port_disp_init(bsp_display_get_ops()));
    lvgl_port_indev_init();

    /* 业务层 */
    app_start();

    ESP_LOGI(TAG, "系统启动完成, 剩余堆 %u 字节", (unsigned)esp_get_free_heap_size());
}
