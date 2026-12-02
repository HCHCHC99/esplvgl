#include <stdio.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_check.h"
#include "driver/i2c.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lvgl_port.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io_interface.h"
#include "esp_lcd_io_spi.h"

#include "esp_lcd_touch_ft5x06.h"       // FT5x06 触摸驱动
#include "esp_lcd_jd9855.h"            // 9855 LCD 驱动

#include "lv_demos.h"                   // LVGL 官方demo
#include "lcd_tk015.h"                  // 自定义或板级LCD头文件
#include "hyn_core.h"

#include "ui.h"                        // 自定义UI
#include "myui.h"                      // 自定义UI

static const char *TAG = "main";       // 日志标签

#define TOUCH_ENABLE  1               // 触摸屏使能开关 1 启用 0 禁用
#define TOUCH_UPDATA  0               // 关闭触摸固件升级, 避免误刷CST820固件

// 屏 触摸I2C地址 0x15 
/* ---------------------- LCD 硬件配置 ---------------------- */
#define TEST_LCD_HOST               SPI2_HOST           // 使用 SPI2 主机
#define TEST_LCD_H_RES              (360)               // 水平分辨率
#define TEST_LCD_V_RES              (360)               // 垂直分辨率
#define TEST_LCD_BIT_PER_PIXEL      (16)                // 每个像素位数 16 位 RGB565

/* LCD 引脚定义 */
#define TEST_PIN_NUM_LCD_CS         (GPIO_NUM_16)       // 片选
#define TEST_PIN_NUM_LCD_PCLK       (GPIO_NUM_6)        // 时钟
#define TEST_PIN_NUM_LCD_DATA0      (GPIO_NUM_15)       // 数据线0 QSPI 模式
#define TEST_PIN_NUM_LCD_DATA1      (GPIO_NUM_7)        // 数据线1 
#define TEST_PIN_NUM_LCD_DATA2      (GPIO_NUM_11)       // 数据线2
#define TEST_PIN_NUM_LCD_DATA3      (GPIO_NUM_12)       // 数据线3
#define TEST_PIN_NUM_LCD_RST        (GPIO_NUM_NC)       // 复位引脚 NC 表示不使用
#define TEST_PIN_NUM_BK_LIGHT       (GPIO_NUM_0)        // 背光控制引脚（-1 表示不用）
#define TEST_LCD_BK_LIGHT_ON_LEVEL  (1)                 // 背光点亮电平
#define TEST_LCD_BK_LIGHT_OFF_LEVEL !TEST_LCD_BK_LIGHT_ON_LEVEL

/* ---------------------- 触摸屏 I2C 配置 ---------------------- */
#define EXAMPLE_TOUCH_I2C_NUM       (1)                 // I2C 端口号
#define EXAMPLE_TOUCH_I2C_CLK_HZ    (400000)            // I2C 时钟 400kHz
#define EXAMPLE_TOUCH_I2C_SCL       (GPIO_NUM_5)        // I2C 时钟线
#define EXAMPLE_TOUCH_I2C_SDA       (GPIO_NUM_4)        // I2C 数据线
#define EXAMPLE_TOUCH_GPIO_INT      (GPIO_NUM_NC)       // 触摸中断引脚，未使用

/* ---------------------- 可调参数 ---------------------- */
/* 触摸读取周期: CST820 刷新率 >100Hz, 10ms 接近传感器更新周期 */
#define TOUCH_READ_PERIOD_MS        (10)

/* LVGL 任务参数 */
#define LVGL_TASK_PRIORITY          (4)
#define LVGL_TASK_STACK_SIZE        (8196)
#define LVGL_TASK_AFFINITY          (-1)
#define LVGL_TASK_MAX_SLEEP_MS      (500)
#define LVGL_TICK_PERIOD_MS         (5)

/* 显示缓冲与方向 */
#define LCD_BUFFER_LINES            (80)
#define LCD_DOUBLE_BUFFER           (1)
#define LCD_SWAP_BYTES              (1)
#define LCD_SWAP_XY                 (0)
#define LCD_MIRROR_X                (1)
#define LCD_MIRROR_Y                (1)

/* QSPI 时钟: 40MHz; ST77916 手册上限 50MHz */
#define LCD_QSPI_CLOCK_HZ           (40 * 1000 * 1000)

/* 显示刷新周期在 sdkconfig 的 CONFIG_LV_DEF_REFR_PERIOD 修改(当前 16ms) */

/* ---------------------- 全局句柄 ---------------------- */
static esp_lcd_panel_io_handle_t lcd_io = NULL;        // LCD 的 IO 句柄 SPI 操作
static esp_lcd_panel_handle_t lcd_panel = NULL;        // LCD 面板句柄（高层控制）

static lv_display_t *lvgl_disp = NULL;                 // LVGL 显示对象
static lv_indev_t *lvgl_touch_indev = NULL;            // LVGL 触摸输入设备

static esp_lcd_panel_io_handle_t tp_io_handle = NULL;  // 触摸屏的 IO 句柄 I2C 操作 
static esp_lcd_touch_handle_t touch_handle = NULL;     // 触摸屏句柄

#define TEST_DELAY_TIME_MS          (3000)             // 未使用

/* ---------------------- LED 测试配置 ---------------------- */
#define LED_ANODE_GPIO0              (GPIO_NUM_39)       // LED阳极 高电平点亮
#define LED_ANODE_GPIO1              (GPIO_NUM_40)       // LED阳极 高电平点亮
#define LED_ANODE_GPIO2              (GPIO_NUM_41)       // LED阳极 高电平点亮
/**
 * @brief LED 初始化函数
 *        配置GPIO 39和40为普通IO口 用于LED测试
 *        40作为阳极 输出高电平 
 */
static esp_err_t led_test_init(void)
{
    
    // 配置GPIO 40为输出模式 阳极
    gpio_config_t anode_config = {
        .pin_bit_mask = BIT64(LED_ANODE_GPIO0) | BIT64(LED_ANODE_GPIO1) | BIT64(LED_ANODE_GPIO2),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    ESP_ERROR_CHECK(gpio_config(&anode_config));
    
    
    // 初始状态： 关闭LED
    gpio_set_level(LED_ANODE_GPIO0, 0);  // 阳极低电平
    gpio_set_level(LED_ANODE_GPIO1, 0);  // 阳极低电平
    gpio_set_level(LED_ANODE_GPIO2, 0);  // 阳极低电平
    
    ESP_LOGI(TAG, "LED test GPIO %d %d %d", LED_ANODE_GPIO0, LED_ANODE_GPIO1, LED_ANODE_GPIO2);
    
    return ESP_OK;
}
/**
 * @brief LED 点亮函数
 *        设置阳极高电平来点亮LED
 */
static void led_test_turn_on(void)
{
    gpio_set_level(LED_ANODE_GPIO0, 1);   // 阳极高电平
    gpio_set_level(LED_ANODE_GPIO1, 1);   // 阳极高电平
    gpio_set_level(LED_ANODE_GPIO2, 1);   // 阳极高电平
    
}
/***
 * @brief LED 关闭函数
 *        设置阳极低电平，阴极高电平来关闭LED
 */
static void led_test_turn_off(void)
{
    gpio_set_level(LED_ANODE_GPIO0, 0);   // 阳极低电平
    gpio_set_level(LED_ANODE_GPIO1, 0);   // 阳极低电平
    gpio_set_level(LED_ANODE_GPIO2, 0);   // 阳极低电平
    
}

/* 信号量，用于同步 LCD 刷新完成 */
static SemaphoreHandle_t refresh_finish = NULL;


/**
 * @brief LCD 刷新完成回调 中断上下文调用
 *        当一帧数据传输完成后，硬件会调用此函数，释放信号量通知任务继续。
 */
IRAM_ATTR static _Bool test_notify_refresh_ready(esp_lcd_panel_io_handle_t panel_io, 
                                                esp_lcd_panel_io_event_data_t *edata, 
                                                void *user_ctx)
{
    BaseType_t need_yield = pdFALSE;
    xSemaphoreGiveFromISR(refresh_finish, &need_yield); // 在中断中释放信号量
    return (need_yield == pdTRUE);                      // 返回是否需要任务切换
}

/**
 * @brief 测试用绘制函数 1 使用 SPI_SWAP_DATA_TX 直接发送位图
 *        在屏幕上绘制 16 条水平色带（每 bit 对应一条），颜色数据采用原始位交换方式。
 *        主要用于验证 SPI 数据格式，可能产生不正确的颜色，仅作硬件测试。
 */
static void test_draw_bitmap(esp_lcd_panel_handle_t panel_handle)
{
    refresh_finish = xSemaphoreCreateBinary();          // 创建二值信号量

    uint16_t row_line = TEST_LCD_V_RES / TEST_LCD_BIT_PER_PIXEL; // 每条色带的行数
    uint8_t byte_per_pixel = TEST_LCD_BIT_PER_PIXEL / 8;         // 每像素字节数
    // 在 DMA 可访问的内存中分配一行的缓冲区
    uint8_t *color = (uint8_t *)heap_caps_calloc(1, row_line * TEST_LCD_H_RES * byte_per_pixel, MALLOC_CAP_DMA);

    // 16 条色带 j 表示当前色带（即当前 bit 位）
    for (int j = 0; j < TEST_LCD_BIT_PER_PIXEL; j++) {
        // 填充颜色数据
        for (int i = 0; i < row_line * TEST_LCD_H_RES; i++) {
            for (int k = 0; k < byte_per_pixel; k++) {
                // 将 BIT(j) 按照 LCD 要求的位序交换后，逐字节填入缓冲区
                color[i * byte_per_pixel + k] = (SPI_SWAP_DATA_TX(BIT(j), TEST_LCD_BIT_PER_PIXEL) >> (k * 8)) & 0xff;
            }
        }
        // 将当前色带数据发送到 LCD
        esp_lcd_panel_draw_bitmap(panel_handle, 0, j * row_line, TEST_LCD_H_RES, (j + 1) * row_line, color);
        // 等待本次传输完成（信号量由刷新回调释放）
        xSemaphoreTake(refresh_finish, portMAX_DELAY);
    }
    free(color);                        // 释放缓冲区
    vSemaphoreDelete(refresh_finish);   // 删除信号量
}

/**
 * @brief 测试用绘制函数 2 手动处理 RGB 格式转换
 *        与函数1类似 但根据像素位数构建正确的颜色值，并处理 RGB 分量顺序RGB->BGR。
 *        颜色值依次为 BIT(j) 对应的 RGB565 或 RGB888并做必要的字节交换。
 *        实际绘制时能显示正确的色带。
 */
static void test_draw_bitmap2(esp_lcd_panel_handle_t panel_handle)
{
    refresh_finish = xSemaphoreCreateBinary();

    uint16_t row_line = TEST_LCD_V_RES / TEST_LCD_BIT_PER_PIXEL; // 每条色带的行数
    uint8_t byte_per_pixel = TEST_LCD_BIT_PER_PIXEL / 8;         // 每像素字节数
    uint8_t *color = (uint8_t *)heap_caps_calloc(1, row_line * TEST_LCD_H_RES * byte_per_pixel, MALLOC_CAP_DMA);

    for (int j = 0; j < TEST_LCD_BIT_PER_PIXEL; j++) {
        for (int i = 0; i < row_line * TEST_LCD_H_RES; i++) {
            uint16_t color_val = BIT(j);    // 只有对应 bit 为 1 其余为 0 如 0x0001, 0x0002 ...
            
            // 根据像素格式进行分量提取与重排
            if (TEST_LCD_BIT_PER_PIXEL == 16) {
                // RGB565 格式：先按标准提取 R(5) G(6) B(5)
                uint16_t r = (color_val >> 11) & 0x1F;
                uint16_t g = (color_val >> 5) & 0x3F;
                uint16_t b = color_val & 0x1F;
                
                // 因为面板配置了 BGR 顺序，这里交换 R 和 B
                color_val = (b << 11) | (g << 5) | r;
                
                // 小端存储：低字节在前
                color[i * 2] = color_val & 0xFF;
                color[i * 2 + 1] = (color_val >> 8) & 0xFF;
            }
            else if (TEST_LCD_BIT_PER_PIXEL == 24 || TEST_LCD_BIT_PER_PIXEL == 32) {
                // 24/32位格式 RGB 转 BGR
                uint8_t r = (color_val >> 16) & 0xFF;
                uint8_t g = (color_val >> 8) & 0xFF;
                uint8_t b = color_val & 0xFF;
                
                color[i * byte_per_pixel] = b;      // B
                color[i * byte_per_pixel + 1] = g;  // G
                color[i * byte_per_pixel + 2] = r;  // R
                
                // 32位时增加 Alpha 通道
                if (byte_per_pixel == 4) {
                    color[i * 4 + 3] = 0xFF;       // 完全不透明
                }
            }
        }
        esp_lcd_panel_draw_bitmap(panel_handle, 0, j * row_line, TEST_LCD_H_RES, (j + 1) * row_line, color);
        xSemaphoreTake(refresh_finish, portMAX_DELAY);
    }
    free(color);
    vSemaphoreDelete(refresh_finish);
}

/**
 * @brief 初始化 LCD QSPI 接口
 *        步骤：初始化 SPI 总线 → 安装面板 IO → 初始化驱动
 */
static esp_err_t lcd_init(void)
{
    ESP_LOGI(TAG, "Initialize SPI bus");

    // 配置 SPI 总线为 QSPI 模式 4 线数据
    const spi_bus_config_t buscfg = SPD2010_PANEL_BUS_QSPI_CONFIG(
        TEST_PIN_NUM_LCD_PCLK,
        TEST_PIN_NUM_LCD_DATA0,
        TEST_PIN_NUM_LCD_DATA1,
        TEST_PIN_NUM_LCD_DATA2,
        TEST_PIN_NUM_LCD_DATA3,
        TEST_LCD_H_RES * TEST_LCD_V_RES * TEST_LCD_BIT_PER_PIXEL / 8  // 最大传输长度（一整帧）
    );
    ESP_RETURN_ON_ERROR(spi_bus_initialize(TEST_LCD_HOST, &buscfg, SPI_DMA_CH_AUTO), TAG, "LCD spi_bus_initialize failed");

    ESP_LOGI(TAG, "Install panel IO");

    // 面板 IO 配置：片选引脚、QSPI 时钟、刷新完成回调
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = TEST_PIN_NUM_LCD_CS,
        .dc_gpio_num = -1,
        .spi_mode = 3,
        .pclk_hz = LCD_QSPI_CLOCK_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = test_notify_refresh_ready,
        .user_ctx = NULL,
        .lcd_cmd_bits = 32,
        .lcd_param_bits = 8,
        .flags = {
            .quad_mode = true,
        },
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(TEST_LCD_HOST, &io_config, &lcd_io), TAG, "LCD esp_lcd_new_panel_io_spi failed");

    ESP_LOGI(TAG, "Install  panel driver");

    // 厂家特定配置：启用 QSPI 接口
    const spd2010_vendor_config_t vendor_config = {
        .flags = {
            .use_qspi_interface = 1,
        },
    };
    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = TEST_PIN_NUM_LCD_RST,                // 复位引脚
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_BGR,            // 像素的 RGB 顺序 BGR
        .bits_per_pixel = TEST_LCD_BIT_PER_PIXEL,
        .vendor_config = (void *) &vendor_config,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_jd9855(lcd_io, &panel_config, &lcd_panel), TAG, "LCD esp_lcd_new_panel_jd9855 failed");

    // 复位并初始化面板，打开显示
    esp_lcd_panel_reset(lcd_panel);
    esp_lcd_panel_init(lcd_panel);
    esp_lcd_panel_disp_on_off(lcd_panel, true);
    // esp_lcd_panel_invert_color(lcd_panel, true); // 反转颜色

    // 设置显示偏移 这里设为0
    esp_lcd_panel_set_gap(lcd_panel, 0, 0);

    return ESP_OK;
}

/**
 * @brief 反初始化 LCD，删除面板和 IO 对象
 */
static esp_err_t lcd_deinit(void)
{
    ESP_RETURN_ON_ERROR(esp_lcd_panel_del(lcd_panel), TAG, "LCD panel deinit failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_del(lcd_io), TAG, "LCD IO deinit failed");
    // 如有需要可释放 SPI 总线和背光引脚，这里注释掉了
    // ESP_RETURN_ON_ERROR(spi_bus_free(EXAMPLE_LCD_SPI_NUM), TAG, "SPI BUS free failed");
    // ESP_RETURN_ON_ERROR(gpio_reset_pin(EXAMPLE_LCD_GPIO_BL), TAG, "Reset BL pin failed");
    return ESP_OK;
}

/**
 * @brief 初始化触摸屏（I2C 接口）
 *        步骤：初始化 I2C 总线 → 创建触摸 IO → 创建触摸设备
 */
static esp_err_t app_touch_init(void)
{
    /* 配置 I2C 参数 */
    const i2c_config_t i2c_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = EXAMPLE_TOUCH_I2C_SDA,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_io_num = EXAMPLE_TOUCH_I2C_SCL,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = EXAMPLE_TOUCH_I2C_CLK_HZ
    };
    ESP_RETURN_ON_ERROR(i2c_param_config(EXAMPLE_TOUCH_I2C_NUM, &i2c_conf), TAG, "I2C configuration failed");
    ESP_RETURN_ON_ERROR(i2c_driver_install(EXAMPLE_TOUCH_I2C_NUM, i2c_conf.mode, 0, 0, 0), TAG, "I2C initialization failed");

    /* 触摸屏硬件配置 */
    const esp_lcd_touch_config_t tp_cfg = {
        .x_max = TEST_LCD_H_RES,                  // 触摸水平最大值
        .y_max = TEST_LCD_V_RES,                  // 触摸垂直最大值
        .rst_gpio_num = GPIO_NUM_NC,              // 未使用外部复位
        .int_gpio_num = GPIO_NUM_NC,
        .levels = {
            .reset = 0,                           // 复位有效电平
            .interrupt = 0,                       // 中断有效电平
        },
        .flags = {
            .swap_xy = 0,      // 交换 XY
            .mirror_x = 1,     // 镜像 X
            .mirror_y = 1,     // Y 轴翻转
        },
    };
    // 使用默认 I2C IO 配置
    const esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_FT5x06_CONFIG();
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)EXAMPLE_TOUCH_I2C_NUM, &tp_io_config, &tp_io_handle), TAG, "");
    // 创建触摸驱动实例
    return esp_lcd_touch_new_i2c_ft5x06(tp_io_handle, &tp_cfg, &touch_handle);
}

/**
 * @brief 初始化 LVGL 图形库
 *        创建 LVGL 任务、添加显示器和触摸输入
 */
static esp_err_t lvgl_init(void)
{
    /* 配置 LVGL 端口 */
    const lvgl_port_cfg_t lvgl_cfg = {
        .task_priority = LVGL_TASK_PRIORITY,
        .task_stack = LVGL_TASK_STACK_SIZE,
        .task_affinity = LVGL_TASK_AFFINITY,
        .task_max_sleep_ms = LVGL_TASK_MAX_SLEEP_MS,
        .timer_period_ms = LVGL_TICK_PERIOD_MS
    };
    ESP_RETURN_ON_ERROR(lvgl_port_init(&lvgl_cfg), TAG, "LVGL port initialization failed");

    /* 添加 LCD 作为 LVGL 显示器 */
    ESP_LOGD(TAG, "Add LCD screen");
    const lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = lcd_io,                            // LCD IO 句柄
        .panel_handle = lcd_panel,                      // LCD 面板句柄
        .buffer_size = TEST_LCD_H_RES * LCD_BUFFER_LINES, // LVGL 缓冲区(像素, 行数可调)
        .double_buffer = LCD_DOUBLE_BUFFER,             // 双缓冲
        .trans_size = 0,                                // 传输块大小
        .hres = TEST_LCD_H_RES,                         // 水平分辨率
        .vres = TEST_LCD_V_RES,                         // 垂直分辨率
        .monochrome = 0,                                // 非单色屏
        .color_format = LV_COLOR_FORMAT_RGB565,         // 颜色格式 RGB565
        /* 旋转设置，必须与 LCD 初始设置一致 */
        .rotation = {
            .swap_xy = LCD_SWAP_XY,                     // 交换 XY
            .mirror_x = LCD_MIRROR_X,                   // X 镜像
            .mirror_y = LCD_MIRROR_Y,                   // Y 镜像
        },
        .flags = {
            .buff_dma = 1,                              // 缓冲区 DMA
            .buff_spiram = 0,                           // 使用 PSRAM
            .sw_rotate = 0,                             // 软件旋转
            .swap_bytes = LCD_SWAP_BYTES,               // 高低字节交换
            .full_refresh = 0,                          // 全屏刷新
            .direct_mode = 0,                           // 直接模式
        }
    };

    lvgl_disp = lvgl_port_add_disp(&disp_cfg);
    if (lvgl_disp == NULL) {
        ESP_LOGE(TAG, "Failed to add display");
        return ESP_FAIL;
    }

#if TOUCH_ENABLE
    /* 添加触摸输入设备: 触摸初始化失败时跳过 */
    if (touch_handle != NULL)
    {
        const lvgl_port_touch_cfg_t touch_cfg = {
            .disp = lvgl_disp,
            .handle = touch_handle,
        };
        lvgl_touch_indev = lvgl_port_add_touch(&touch_cfg);

        if (lvgl_touch_indev != NULL)
        {
            /* 固定 10ms 采样, 与 CST820 约 10ms 的更新周期匹配 */
            lvgl_port_lock(0);
            lv_timer_t *read_timer = lv_indev_get_read_timer(lvgl_touch_indev);
            if (read_timer != NULL)
            {
                lv_timer_set_period(read_timer, TOUCH_READ_PERIOD_MS);
            }
            lvgl_port_unlock();
        }
    }
#endif

    return ESP_OK;
}

/**
 * @brief 在 LVGL 中显示界面内容
 *        此处默认运行 LVGL 官方的 widgets demo
 *        也可以替换为自定义 ui_init() 或 my_ui_init()
 */
static void app_main_display(void)
{
    /* 获取 LVGL 任务锁 */
    lvgl_port_lock(0);

    /* 运行 LVGL 官方 demo */
    lv_demo_widgets();
    // lv_demo_stress();    // 压力测试 demo

    // 自定义 UI
    // ui_init();
    // my_ui_init();

    /* 释放锁 */
    lvgl_port_unlock();

}

#define test_lvgl 1   // 

/**
 * @brief 应用程序主入口
 *        根据 test_lvgl 宏选择执行 LVGL 界面或硬件测试绘图
 */
void app_main(void)
{

#if TOUCH_UPDATA    // 触摸屏升级功能 
    /* 触摸驱动升级功能 */
    touch_init();
#endif
    
    /* 先初始化 LCD: 即使触摸异常, 屏幕也要能显示 */
    ESP_ERROR_CHECK(lcd_init());

#if TOUCH_ENABLE
    /* 初始化触摸屏: 失败不重启, 只关闭触摸功能 */
    esp_err_t touch_ret = app_touch_init();
    if (touch_ret != ESP_OK)
    {
        ESP_LOGE(TAG, "触摸初始化失败(%s), 跳过触摸, 仅显示", esp_err_to_name(touch_ret));
        touch_handle = NULL;
    }
#endif

    // led_test_init(); // 初始化 LED 测试


#if test_lvgl
    /* ---- LVGL 模式 ---- */
    
    lvgl_init();
    app_main_display();

#else
    /* ---- 低层测试模式 ---- */
    int n = 0;
    while (1) {
        // 交替执行两种测试绘图函数
        if (n % 2)
            test_draw_bitmap(lcd_panel);   // 绘制原始位交换色带（颜色可能不正确）
        else
            test_draw_bitmap2(lcd_panel);  // 绘制正确格式的色带
        ESP_LOGI(TAG, "======%d=======", n);
        n++;
        vTaskDelay(pdMS_TO_TICKS(100));    // 100ms 间隔
    }
#endif

    /* 主循环无需操作，仅保持任务存活 */
    while (1) {

        // led_test_turn_on(); // 打开 LED 测试
        // vTaskDelay(pdMS_TO_TICKS(1000));// 1s
        // led_test_turn_off(); // 关闭 LED 测试
        vTaskDelay(pdMS_TO_TICKS(1000));// 1s
    }
}