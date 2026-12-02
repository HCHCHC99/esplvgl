/**
 ****************************************************************************************************
 * @file        main.cpp
 * @brief       人脸检测 + 眼睛跟随
 *              摄像头采集 -> esp-dl 人脸检测 -> SPI 屏上的眼睛看向人脸方向
 * @note        硬件: 正点原子 DNESP32S3 开发板 + OV5640 + 2.4寸 SPI 屏
 ****************************************************************************************************
 */

#include <stdio.h>
#include <string.h>
#include <math.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "esp_spiffs.h"
#include "esp_task_wdt.h"
#include "driver/gpio.h"

#include "human_face_detect.hpp"
#include "human_face_recognition.hpp"

extern "C" {
#include "esp_camera.h"
}

#include "led.h"
#include "my_spi.h"
#include "myiic.h"
#include "xl9555.h"
#include "spilcd.h"

#define TAG "FACE_EYE"

/* ---------------- 摄像头引脚（正点原子 DNESP32S3） ---------------- */
#define CAM_PIN_PWDN    GPIO_NUM_NC     /* 由 XL9555 控制 */
#define CAM_PIN_RESET   GPIO_NUM_NC     /* 由 XL9555 控制 */
#define CAM_PIN_VSYNC   GPIO_NUM_47
#define CAM_PIN_HREF    GPIO_NUM_48
#define CAM_PIN_PCLK    GPIO_NUM_45
#define CAM_PIN_XCLK    GPIO_NUM_NC     /* 模块自带 24MHz 晶振 */
#define CAM_SIOD_PIN    GPIO_NUM_NC     /* 复用 myiic 的 I2C1 总线 */
#define CAM_SIOC_PIN    GPIO_NUM_NC
#define CAM_PIN_D0      GPIO_NUM_4
#define CAM_PIN_D1      GPIO_NUM_5
#define CAM_PIN_D2      GPIO_NUM_6
#define CAM_PIN_D3      GPIO_NUM_7
#define CAM_PIN_D4      GPIO_NUM_15
#define CAM_PIN_D5      GPIO_NUM_16
#define CAM_PIN_D6      GPIO_NUM_17
#define CAM_PIN_D7      GPIO_NUM_18

#define CAM_PWDN(x)     do { x ? (xl9555_pin_write(OV_PWDN_IO, 1)) : (xl9555_pin_write(OV_PWDN_IO, 0)); } while (0)
#define CAM_RST(x)      do { x ? (xl9555_pin_write(OV_RESET_IO, 1)) : (xl9555_pin_write(OV_RESET_IO, 0)); } while (0)

/* ---------------- 眼睛绘制参数（横屏 320x240） ---------------- */
#define EYE_AREA_X      40              /* 眼睛刷新区域左上角 X */
#define EYE_AREA_Y      55              /* 眼睛刷新区域左上角 Y */
#define EYE_AREA_W      240             /* 刷新区域宽 */
#define EYE_AREA_H      140             /* 刷新区域高 */

#define EYE_R           40              /* 眼球半径 */
#define PUPIL_R         16              /* 瞳孔半径 */
#define EYE_LEFT_CX     100             /* 左眼中心 X */
#define EYE_RIGHT_CX    220             /* 右眼中心 X */
#define EYE_CY          120             /* 眼睛中心 Y */
#define PUPIL_MAX       18.0f           /* 瞳孔最大偏移像素 */

#define GAZE_DIR_X      1.0f            /* 左右方向修正, 反了改成 -1.0f */
#define GAZE_DIR_Y      1.0f            /* 上下方向修正, 反了改成 -1.0f */

#define SHOW_CAMERA_PREVIEW  1          /* 1: 屏幕显示摄像头画面+人脸框(调试)  0: 显示眼睛 */

#define CAM_FRAME_SIZE      FRAMESIZE_QVGA    /* 320x240, 人脸像素更多, 识别更稳 */
#define DISP_SCALE          2                 /* 预览放大倍数: 160x120 -> 320x240 */

static uint16_t *s_eye_buf = NULL;              /* 眼睛区域帧缓冲(PSRAM) */
static uint16_t *s_disp_buf = NULL;             /* 预览显示缓冲(PSRAM) */
static volatile float s_target_x = 0.0f;        /* 检测得到的目标注视偏移 -1~1 */
static volatile float s_target_y = 0.0f;
static volatile bool s_face_ok = false;         /* 当前是否检测到人脸 */

/* 人脸框时序滤波: 坐标指数平滑 + 漏检短时保持, 防止框闪烁 */
#define FACE_HOLD_FRAMES    8           /* 漏检后继续显示帧数, 约 0.5 秒(15fps) */
#define FACE_EMA_ALPHA      0.35f       /* 坐标平滑系数, 越小越稳但越滞后 */

static float s_box_x1 = 0.0f;
static float s_box_y1 = 0.0f;
static float s_box_x2 = 0.0f;
static float s_box_y2 = 0.0f;
static int s_face_miss = FACE_HOLD_FRAMES;

/* ---------------- 人脸识别 ---------------- */
#define BOOT_GPIO_PIN        GPIO_NUM_0
#define DB_PATH              "/spiffs/face.db"
#define RECOG_INTERVAL       5              /* 每 5 帧做一次识别, 降低负载 */

#define COLOR_KNOWN          0xE007         /* 已注册: 绿色(RGB565 字节交换) */
#define COLOR_UNKNOWN        0x00F8         /* 陌生人: 红色 */

static HumanFaceRecognizer *s_recognizer = NULL;
static volatile bool s_enroll_req = false;
static volatile int64_t s_enroll_req_time = 0;
static volatile bool s_delete_req = false;
static volatile int s_enroll_remain = 0;    /* 注册还需采集的帧数 */
static int64_t s_last_known_time = 0;       /* 最近一次识别成功的时间 */

/* 刷屏与卡死诊断 */
#define DMA_BLOCK_LINES     16              /* 每次刷新的行数 */
static uint16_t *s_dma_buf = NULL;          /* 内部 DMA 分块缓冲 */
static volatile int64_t s_last_frame_time = 0;  /* 检测任务最后完成一帧的时间 */
static volatile int s_stage = 0;            /* 当前阶段: 0取帧 1检测 2识别 3绘制 4刷屏 */

/**
 * @brief       挂载 SPIFFS(storage 分区), 用于存储人脸特征库
 */
static esp_err_t mount_storage(void)
{
    esp_vfs_spiffs_conf_t conf = {};
    conf.base_path = "/spiffs";
    conf.partition_label = "storage";
    conf.max_files = 4;
    conf.format_if_mount_failed = true;

    esp_err_t err = esp_vfs_spiffs_register(&conf);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "SPIFFS 挂载失败 0x%x", err);
        return err;
    }

    size_t total = 0;
    size_t used = 0;

    if (esp_spiffs_info("storage", &total, &used) == ESP_OK)
    {
        ESP_LOGI(TAG, "SPIFFS 挂载成功, 总 %d KB, 已用 %d KB",
                 (int)(total / 1024), (int)(used / 1024));
    }

    return ESP_OK;
}

/**
 * @brief       BOOT 键处理任务: 长按 2 秒注册, 短按删除最近一个
 */
static void button_task(void *arg)
{
    gpio_config_t io = {};
    io.pin_bit_mask = 1ULL << BOOT_GPIO_PIN;
    io.mode = GPIO_MODE_INPUT;
    io.pull_up_en = GPIO_PULLUP_ENABLE;
    io.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&io);

    int press_ms = 0;
    bool long_sent = false;

    while (1)
    {
        int64_t now_check = esp_timer_get_time();

        /* 检测任务超过 5 秒没完成一帧, 打印卡住的阶段 */
        if (s_last_frame_time != 0 && now_check - s_last_frame_time > 5000000)
        {
            static int64_t last_warn = 0;

            if (now_check - last_warn > 5000000)
            {
                last_warn = now_check;
                ESP_LOGE(TAG, "检测任务卡住, 阶段 %d (0取帧 1检测 2识别 3绘制 4刷屏)", s_stage);
            }
        }

        if (gpio_get_level(BOOT_GPIO_PIN) == 0)
        {
            press_ms += 20;

            if (press_ms >= 2000 && !long_sent)
            {
                long_sent = true;
                s_enroll_req = true;
                s_enroll_req_time = esp_timer_get_time();
                ESP_LOGI(TAG, "长按: 请求注册当前人脸");
            }
        }
        else
        {
            if (!long_sent && press_ms > 50 && press_ms < 1000)
            {
                s_delete_req = true;
                ESP_LOGI(TAG, "短按: 请求删除最近录入");
            }

            press_ms = 0;
            long_sent = false;
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

/**
 * @brief       写一个像素到眼睛缓冲(带区域裁剪)
 */
static inline void buf_pixel(int x, int y, uint16_t color)
{
    int lx = x - EYE_AREA_X;
    int ly = y - EYE_AREA_Y;

    if (lx < 0 || lx >= EYE_AREA_W || ly < 0 || ly >= EYE_AREA_H)
    {
        return;
    }

    s_eye_buf[ly * EYE_AREA_W + lx] = color;
}

/**
 * @brief       在眼睛缓冲中画实心圆
 */
static void buf_fill_circle(int cx, int cy, int r, uint16_t color)
{
    for (int dy = -r; dy <= r; dy++)
    {
        int dx = (int)sqrtf((float)(r * r - dy * dy));

        for (int x = cx - dx; x <= cx + dx; x++)
        {
            buf_pixel(x, cy + dy, color);
        }
    }
}

/**
 * @brief       绘制一帧眼睛
 * @param       gx: 水平注视偏移 -1~1
 * @param       gy: 垂直注视偏移 -1~1
 */
static void draw_eyes(float gx, float gy)
{
    /* 背景清黑 */
    memset(s_eye_buf, 0, EYE_AREA_W * EYE_AREA_H * sizeof(uint16_t));

    int ox = (int)(gx * PUPIL_MAX);
    int oy = (int)(gy * PUPIL_MAX);

    /* 白眼球 */
    buf_fill_circle(EYE_LEFT_CX, EYE_CY, EYE_R, WHITE);
    buf_fill_circle(EYE_RIGHT_CX, EYE_CY, EYE_R, WHITE);

    /* 黑瞳孔 */
    buf_fill_circle(EYE_LEFT_CX + ox, EYE_CY + oy, PUPIL_R, BLACK);
    buf_fill_circle(EYE_RIGHT_CX + ox, EYE_CY + oy, PUPIL_R, BLACK);

    /* 高光 */
    buf_fill_circle(EYE_LEFT_CX + ox - 6, EYE_CY + oy - 6, 4, WHITE);
    buf_fill_circle(EYE_RIGHT_CX + ox - 6, EYE_CY + oy - 6, 4, WHITE);
}

/**
 * @brief       在摄像头画面上画人脸框
 * @param       buf: RGB565 像素缓冲
 * @param       w: 画面宽
 * @param       h: 画面高
 * @param       x1,y1,x2,y2: 人脸框坐标
 * @param       color: 框颜色
 */
static void draw_face_box(uint16_t *buf, int w, int h, int x1, int y1, int x2, int y2, uint16_t color)
{
    if (x1 < 0) x1 = 0;
    if (y1 < 0) y1 = 0;
    if (x2 > w - 1) x2 = w - 1;
    if (y2 > h - 1) y2 = h - 1;

    if (x1 >= x2 || y1 >= y2)
    {
        return;
    }

    /* 线宽 3 像素 */
    for (int t = 0; t < 3; t++)
    {
        int yy1 = y1 + t;
        int yy2 = y2 - t;
        int xx1 = x1 + t;
        int xx2 = x2 - t;

        if (yy1 > yy2 || xx1 > xx2)
        {
            break;
        }

        for (int x = xx1; x <= xx2; x++)
        {
            buf[yy1 * w + x] = color;
            buf[yy2 * w + x] = color;
        }

        for (int y = yy1; y <= yy2; y++)
        {
            buf[y * w + xx1] = color;
            buf[y * w + xx2] = color;
        }
    }
}

/**
 * @brief       摄像头初始化
 * @param       无
 * @retval      esp_err_t
 */
static esp_err_t init_camera(void)
{
    camera_config_t cfg = {};

    cfg.pin_pwdn = CAM_PIN_PWDN;
    cfg.pin_reset = CAM_PIN_RESET;
    cfg.pin_xclk = CAM_PIN_XCLK;
    cfg.pin_sccb_sda = CAM_SIOD_PIN;
    cfg.pin_sccb_scl = CAM_SIOC_PIN;
    cfg.sccb_i2c_port = I2C_NUM_1;      /* 复用 myiic 已安装的 I2C1 */
    cfg.pin_d7 = CAM_PIN_D7;
    cfg.pin_d6 = CAM_PIN_D6;
    cfg.pin_d5 = CAM_PIN_D5;
    cfg.pin_d4 = CAM_PIN_D4;
    cfg.pin_d3 = CAM_PIN_D3;
    cfg.pin_d2 = CAM_PIN_D2;
    cfg.pin_d1 = CAM_PIN_D1;
    cfg.pin_d0 = CAM_PIN_D0;
    cfg.pin_vsync = CAM_PIN_VSYNC;
    cfg.pin_href = CAM_PIN_HREF;
    cfg.pin_pclk = CAM_PIN_PCLK;
    cfg.xclk_freq_hz = 24000000;
    cfg.ledc_timer = LEDC_TIMER_0;
    cfg.ledc_channel = LEDC_CHANNEL_0;
    cfg.pixel_format = PIXFORMAT_RGB565;
    cfg.frame_size = CAM_FRAME_SIZE;
    cfg.jpeg_quality = 12;
    cfg.fb_count = 2;
    cfg.fb_location = CAMERA_FB_IN_PSRAM;
    cfg.grab_mode = CAMERA_GRAB_LATEST;

    if (CAM_PIN_PWDN == GPIO_NUM_NC)
    {
        CAM_PWDN(0);
    }

    if (CAM_PIN_RESET == GPIO_NUM_NC)
    {
        CAM_RST(0);
        vTaskDelay(pdMS_TO_TICKS(20));
        CAM_RST(1);
        vTaskDelay(pdMS_TO_TICKS(20));
    }

    esp_err_t err = esp_camera_init(&cfg);

    if (err != ESP_OK)
    {
        ESP_LOGE(TAG, "摄像头初始化失败 0x%x", err);
        return err;
    }

    sensor_t *s = esp_camera_sensor_get();

    if (s->id.PID == OV3660_PID)
    {
        s->set_vflip(s, 1);
        s->set_brightness(s, 1);
        s->set_saturation(s, -2);
    }
    else if (s->id.PID == OV5640_PID)
    {
        s->set_vflip(s, 1);
    }

    ESP_LOGI(TAG, "摄像头初始化完成 PID=0x%x", s->id.PID);
    return ESP_OK;
}

/**
 * @brief       人脸检测任务(固定 core0)
 */
static void detect_task(void *arg)
{
    ESP_LOGI(TAG, "正在加载人脸检测模型...");

    HumanFaceDetect *detector = new HumanFaceDetect();

    /* 适当降低阈值, 提高检出率 */
    detector->set_score_thr(0.3f, 0);
    detector->set_score_thr(0.3f, 1);

    ESP_LOGI(TAG, "正在加载人脸识别模型...");
    s_recognizer = new HumanFaceRecognizer(DB_PATH);
    ESP_LOGI(TAG, "模型加载完成, 人脸库人数 %d", s_recognizer->get_num_feats());

    /* 加入任务看门狗: 刷屏若阻塞超过5秒, 自动重启恢复 */
    esp_task_wdt_add(NULL);

    int64_t fps_tick = esp_timer_get_time();
    uint32_t frame_cnt = 0;
    int null_cnt = 0;

    while (1)
    {
        s_stage = 0;
        camera_fb_t *fb = esp_camera_fb_get();

        if (fb == NULL)
        {
            null_cnt++;

            /* 摄像头断流时也推进漏检计数, 避免框一直挂着 */
            if (s_face_miss < FACE_HOLD_FRAMES)
            {
                s_face_miss++;
            }

            /* 连续 3 秒拿不到帧, 在屏幕上提示 */
            if (null_cnt == 30)
            {
                spilcd_show_string(60, 100, 220, 16, 16, "NO CAMERA SIGNAL", 0x00F8);
                ESP_LOGE(TAG, "摄像头无数据, 检查 DVP 排线和供电");
            }

            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        null_cnt = 0;
        s_stage = 1;

        dl::image::img_t img = {};
        img.data = fb->buf;
        img.width = (uint16_t)fb->width;
        img.height = (uint16_t)fb->height;
        img.pix_type = dl::image::DL_IMAGE_PIX_TYPE_RGB565BE;

        auto &results = detector->run(img);

        /* 取面积最大的人脸作为注视目标 */
        const dl::detect::result_t *best = NULL;
        int best_area = 0;

        for (const auto &res : results)
        {
            int area = (res.box[2] - res.box[0]) * (res.box[3] - res.box[1]);

            if (area > best_area)
            {
                best_area = area;
                best = &res;
            }
        }

        int face_x1 = 0;
        int face_y1 = 0;
        int face_x2 = 0;
        int face_y2 = 0;
        bool has_face = false;
        float face_score = 0.0f;

        /* 每 5 帧做一次人脸识别 */
        s_stage = 2;
        int recog_id = -1;
        float recog_sim = 0.0f;

        if (best != NULL && (frame_cnt % RECOG_INTERVAL) == 0 && s_recognizer != NULL)
        {
            auto recog = s_recognizer->recognize(img, results);

            if (!recog.empty())
            {
                recog_id = (int)recog[0].id;
                recog_sim = recog[0].similarity;
            }
        }

        /* 识别结果保持 1.5 秒, 避免红绿来回闪 */
        if (recog_id >= 0)
        {
            s_last_known_time = esp_timer_get_time();
        }

        bool is_known = (esp_timer_get_time() - s_last_known_time < 1500000);

        /* 长按 BOOT 注册: 连续采集 3 帧, 提高注册质量 */
        if (s_enroll_req && s_recognizer != NULL)
        {
            if (best != NULL)
            {
                s_enroll_req = false;
                s_enroll_remain = 3;
                ESP_LOGI(TAG, "开始注册, 请保持正脸...");
            }
            else if (esp_timer_get_time() - s_enroll_req_time > 5000000)
            {
                s_enroll_req = false;
                ESP_LOGW(TAG, "注册超时: 5 秒内未检测到人脸");
            }
        }

        if (s_enroll_remain > 0 && best != NULL && s_recognizer != NULL)
        {
            if (s_recognizer->enroll(img, results) == ESP_OK)
            {
                s_enroll_remain--;
                ESP_LOGI(TAG, "注册采样 %d/3, 人脸库人数 %d",
                         3 - s_enroll_remain, s_recognizer->get_num_feats());
            }
        }

        /* 短按 BOOT 删除最近录入 */
        if (s_delete_req && s_recognizer != NULL)
        {
            s_delete_req = false;
            s_recognizer->delete_last_feat();
            ESP_LOGI(TAG, "已删除最近录入, 剩余 %d 人", s_recognizer->get_num_feats());
        }

        if (best != NULL && fb->width > 0 && fb->height > 0)
        {
            float x1 = (float)best->box[0];
            float y1 = (float)best->box[1];
            float x2 = (float)best->box[2];
            float y2 = (float)best->box[3];

            /* 重新出现时直接赋值, 连续跟踪时做指数平滑 */
            if (s_face_miss >= FACE_HOLD_FRAMES)
            {
                s_box_x1 = x1;
                s_box_y1 = y1;
                s_box_x2 = x2;
                s_box_y2 = y2;
            }
            else
            {
                s_box_x1 += (x1 - s_box_x1) * FACE_EMA_ALPHA;
                s_box_y1 += (y1 - s_box_y1) * FACE_EMA_ALPHA;
                s_box_x2 += (x2 - s_box_x2) * FACE_EMA_ALPHA;
                s_box_y2 += (y2 - s_box_y2) * FACE_EMA_ALPHA;
            }

            s_face_miss = 0;
            face_score = best->score;
        }
        else
        {
            if (s_face_miss < FACE_HOLD_FRAMES)
            {
                s_face_miss++;
            }
        }

        /* 漏检未超过保持时间, 沿用上一次的框, 避免一闪一闪 */
        if (s_face_miss < FACE_HOLD_FRAMES && fb->width > 0 && fb->height > 0)
        {
            face_x1 = (int)s_box_x1;
            face_y1 = (int)s_box_y1;
            face_x2 = (int)s_box_x2;
            face_y2 = (int)s_box_y2;
            has_face = true;

            float cx = (s_box_x1 + s_box_x2) * 0.5f;
            float cy = (s_box_y1 + s_box_y2) * 0.5f;

            float gx = (cx - fb->width * 0.5f) / (fb->width * 0.5f);
            float gy = (cy - fb->height * 0.5f) / (fb->height * 0.5f);

            if (gx > 1.0f) gx = 1.0f;
            if (gx < -1.0f) gx = -1.0f;
            if (gy > 1.0f) gy = 1.0f;
            if (gy < -1.0f) gy = -1.0f;

            s_target_x = gx * GAZE_DIR_X;
            s_target_y = gy * GAZE_DIR_Y;
            s_face_ok = true;
        }
        else
        {
            s_target_x = 0.0f;
            s_target_y = 0.0f;
            s_face_ok = false;
        }

        s_stage = 3;

#if SHOW_CAMERA_PREVIEW
        /* 预览模式: 横屏 320x240, 画面按屏幕尺寸自适应缩放并居中 */
        const uint16_t *src = (const uint16_t *)fb->buf;
        int sw = fb->width;
        int sh = fb->height;
        int dw = spilcddev.width;
        int dh = spilcddev.height;

        /* 整数缩放倍数, 取宽高方向较小值 */
        int scale = dw / sw;
        int scale_y = dh / sh;

        if (scale_y < scale)
        {
            scale = scale_y;
        }

        if (scale < 1)
        {
            scale = 1;
        }

        int ow = sw * scale;
        int oh = sh * scale;
        int ox = (dw - ow) / 2;
        int oy = (dh - oh) / 2;

        /* 黑边 */
        for (int y = 0; y < dh; y++)
        {
            uint16_t *row = s_disp_buf + y * dw;
            bool in_y = (y >= oy && y < oy + oh);

            for (int x = 0; x < dw; x++)
            {
                if (!in_y || x < ox || x >= ox + ow)
                {
                    row[x] = 0x0000;
                }
            }
        }

        /* 缩放填充画面区域 */
        for (int dy = 0; dy < oh; dy++)
        {
            uint16_t *dst_row = s_disp_buf + (oy + dy) * dw;
            const uint16_t *src_row = src + (dy / scale) * sw;

            for (int dx = 0; dx < ow; dx++)
            {
                dst_row[ox + dx] = src_row[dx / scale];
            }
        }

        /* 人脸框用同一套缩放参数映射 */
        if (has_face)
        {
            int box_x1 = ox + scale * face_x1;
            int box_y1 = oy + scale * face_y1;
            int box_x2 = ox + scale * face_x2;
            int box_y2 = oy + scale * face_y2;

            int box_color = is_known ? COLOR_KNOWN : COLOR_UNKNOWN;

            draw_face_box(s_disp_buf, dw, dh, box_x1, box_y1, box_x2, box_y2, box_color);
        }

        s_stage = 4;

        /* 分块刷屏: 先拷到内部 DMA 缓冲再发送, 避免 PSRAM 大块 DMA 失败 */
        for (int y = 0; y < dh; y += DMA_BLOCK_LINES)
        {
            int h = (dh - y > DMA_BLOCK_LINES) ? DMA_BLOCK_LINES : (dh - y);

            if (s_dma_buf != NULL)
            {
                memcpy(s_dma_buf, s_disp_buf + y * dw, dw * h * sizeof(uint16_t));
                esp_lcd_panel_draw_bitmap(panel_handle, 0, y, dw, y + h, s_dma_buf);
            }
            else
            {
                esp_lcd_panel_draw_bitmap(panel_handle, 0, y, dw, y + h, s_disp_buf + y * dw);
            }
        }

        s_last_frame_time = esp_timer_get_time();
        esp_task_wdt_reset();
#endif

        esp_camera_fb_return(fb);

        frame_cnt++;

        int64_t now = esp_timer_get_time();

        /* 每 1 秒打印一次人脸坐标 */
        if (now - fps_tick >= 1000000)
        {
            float fps = frame_cnt * 1000000.0f / (now - fps_tick);

            if (has_face)
            {
                ESP_LOGI(TAG, "人脸框 [%d,%d,%d,%d], score %.2f, %s%s, 帧率 %.1f fps",
                         face_x1, face_y1, face_x2, face_y2, face_score,
                         is_known ? "已注册" : "陌生人",
                         (recog_id >= 0) ? " (本帧识别成功)" : "",
                         fps);
            }
            else
            {
                ESP_LOGI(TAG, "未检测到人脸, 帧率 %.1f fps", fps);
            }

            frame_cnt = 0;
            fps_tick = now;

            ESP_LOGI(TAG, "内存: 内部 %d 字节, PSRAM %d 字节",
                     (int)esp_get_free_heap_size(),
                     (int)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        }

        /* 让出 CPU, 避免 idle 任务被饿死触发看门狗 */
        vTaskDelay(pdMS_TO_TICKS(1));
    }
}

/**
 * @brief       眼睛渲染任务(固定 core1)
 */
static void eye_task(void *arg)
{
    float gx = 0.0f;
    float gy = 0.0f;

    while (1)
    {
        float tx = s_target_x;
        float ty = s_target_y;

        /* 一阶低通, 让瞳孔平滑跟随, 不抖动 */
        gx += (tx - gx) * 0.25f;
        gy += (ty - gy) * 0.25f;

        draw_eyes(gx, gy);

        esp_lcd_panel_draw_bitmap(panel_handle,
                                  EYE_AREA_X, EYE_AREA_Y,
                                  EYE_AREA_X + EYE_AREA_W,
                                  EYE_AREA_Y + EYE_AREA_H,
                                  s_eye_buf);

        vTaskDelay(pdMS_TO_TICKS(33));
    }
}

/**
 * @brief       程序入口
 */
extern "C" void app_main(void)
{
    esp_err_t ret = nvs_flash_init();

    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
    {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ESP_ERROR_CHECK(nvs_flash_init());
    }

    /* 降低 esp-dl 日志输出 */
    esp_log_level_set("dl", ESP_LOG_WARN);

    led_init();
    my_spi_init();
    myiic_init();
    xl9555_init();
    spilcd_init();

    if (init_camera() != ESP_OK)
    {
        spilcd_clear(WHITE);
        spilcd_show_string(10, 100, 300, 16, 16, "CAMERA INIT FAIL", 0x00F8);
        ESP_LOGE(TAG, "摄像头初始化失败, 检查 DVP 排线与供电");
        return;
    }

#if SHOW_CAMERA_PREVIEW
    /* 预览模式: 屏幕直接显示摄像头画面和人脸框, 不使用眼睛任务 */
    (void)eye_task;

    s_disp_buf = (uint16_t *)heap_caps_malloc(spilcddev.width * spilcddev.height * sizeof(uint16_t),
                                              MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (s_disp_buf == NULL)
    {
        ESP_LOGE(TAG, "显示缓冲分配失败");
        return;
    }

    spilcd_clear(BLACK);

    /* 内部 DMA 分块缓冲(优先内部 RAM, 失败则直接传输) */
    s_dma_buf = (uint16_t *)heap_caps_malloc(spilcddev.width * DMA_BLOCK_LINES * sizeof(uint16_t),
                                             MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);

    if (s_dma_buf == NULL)
    {
        ESP_LOGW(TAG, "内部 DMA 缓冲分配失败, 回退直接传输");
    }

    /* 挂载存储并启动按键任务 */
    mount_storage();
    xTaskCreatePinnedToCore(button_task, "button", 4096, NULL, 2, NULL, 1);

    xTaskCreatePinnedToCore(detect_task, "detect", 24 * 1024, NULL, 6, NULL, 0);
#else
    /* 眼睛区域缓冲放到 PSRAM */
    s_eye_buf = (uint16_t *)heap_caps_malloc(EYE_AREA_W * EYE_AREA_H * sizeof(uint16_t),
                                             MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    if (s_eye_buf == NULL)
    {
        ESP_LOGE(TAG, "眼睛缓冲分配失败");
        return;
    }

    /* 整屏清黑 */
    spilcd_clear(BLACK);

    /* core0 跑检测, core1 跑眼睛渲染 */
    xTaskCreatePinnedToCore(detect_task, "detect", 12 * 1024, NULL, 6, NULL, 0);
    xTaskCreatePinnedToCore(eye_task, "eye", 4096, NULL, 3, NULL, 1);
#endif
}
