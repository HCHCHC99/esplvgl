/**
 *******************************************************************************
 * @file  lv_conf.h
 * @brief LVGL v9 配置（HC32F460 + JD9855 360x360 QSPI + CST820 单点触摸）。
 *
 *  用法(三选一):
 *    1) 把这个文件放到编译器的 include 路径里, 并定义宏 LV_CONF_INCLUDE_SIMPLE
 *    2) 定义宏 LV_CONF_PATH=".../hc32f460_lvgl_port/lv_conf.h"
 *    3) 直接放到 lvgl 目录的上一级(即 lvgl-master 的兄弟目录), 默认路径会自动找
 *
 *  说明: 未在此文件定义的项目全部走 lv_conf_internal.h 的默认值,
 *        所以这是一个"精简配置", 不是 lv_conf_template.h 的完整拷贝。
 *******************************************************************************
 */
#ifndef LV_CONF_H
#define LV_CONF_H

/*====================
   COLOR SETTINGS
 *====================*/

/* 默认色彩格式 = RGB565。ST77916 走 COLMOD=0x55, 16bit/像素。
 * 注意: LVGL 9.4 起 LV_COLOR_DEPTH 已废弃(会出 #warning), 改用本宏;
 *       若你换回 9.0~9.2 的 LVGL, 把下面这行换成 #define LV_COLOR_DEPTH 16。 */
#define LV_COLOR_FORMAT_DEFAULT     LV_COLOR_FORMAT_RGB565

/*====================
   MEMORY SETTINGS
 *====================*/

/* 用 LVGL 自带的 TLSF 分配器, 不依赖 newlib 的 malloc(Keil 下更可控) */
#define LV_USE_STDLIB_MALLOC        LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_STRING        LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF       LV_STDLIB_BUILTIN

/* LVGL 堆: 只放控件对象/样式/绘制临时数据, 帧缓冲是静态数组, 不占这里。
 * 188KB SRAM 下给 32KB 比较稳; 控件多可加到 48KB, 同时把
 * LCD_LV_BUF_LINES 降到 30 行。 */
#define LV_MEM_SIZE                 (32U * 1024U)

/*====================
   HAL SETTINGS
 *====================*/

/* 裸机, 不用 OS 适配层 */
#define LV_USE_OS                   LV_OS_NONE

/* 刷新周期 16ms ≈ 60Hz 上限。实际帧率受 QSPI 带宽限制, 见 README 的带宽表。 */
#define LV_DEF_REFR_PERIOD          16

/* 360x360 / 1.85" ≈ 195 DPI, 取一个中间值让默认字号看起来正常 */
#define LV_DPI_DEF                  195

/*====================
   LOG / ASSERT
 *====================*/

#define LV_USE_LOG                  0

#define LV_USE_ASSERT_NULL          1
#define LV_USE_ASSERT_MALLOC        1
#define LV_USE_ASSERT_STYLE         0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ           0

/*====================
   FONT
 *====================*/

/* 只要 14px 内置字体, 省 Flash */
#define LV_FONT_MONTSERRAT_12       0
#define LV_FONT_MONTSERRAT_14       1
#define LV_FONT_MONTSERRAT_16       0
#define LV_FONT_MONTSERRAT_20       0
#define LV_FONT_MONTSERRAT_24       0
#define LV_FONT_MONTSERRAT_28       0
#define LV_FONT_DEFAULT             &lv_font_montserrat_14

/* 中文界面时打开:
 *   #define LV_FONT_CUSTOM_DECLARE  LV_FONT_DECLARE(my_font_cn_16)
 * 然后把 LV_FONT_DEFAULT 指向它, 并编译对应字体 .c */

/*====================
   WIDGETS
 *====================*/

#define LV_USE_ARC                  1
#define LV_USE_BAR                  1
#define LV_USE_BUTTON               1
#define LV_USE_BUTTONMATRIX         0
#define LV_USE_CANVAS               0
#define LV_USE_CHART                0
#define LV_USE_CHECKBOX             1
/* 日历强制依赖下拉框, 关掉下拉框就必须连日历一起关, 否则 lvgl 会 #error */
#define LV_USE_CALENDAR             0
#define LV_USE_DROPDOWN             0
#define LV_USE_IMAGE                1
#define LV_USE_IMAGEBUTTON          0
#define LV_USE_KEYBOARD             0
#define LV_USE_LABEL                1
#define LV_USE_LED                  0
#define LV_USE_LINE                 0
#define LV_USE_LIST                 0
#define LV_USE_MENU                 0
#define LV_USE_ROLLER               0
#define LV_USE_SCALE                0
#define LV_USE_SLIDER               1
#define LV_USE_SPAN                 0
#define LV_USE_SPINBOX              0
#define LV_USE_SPINNER              1
#define LV_USE_SWITCH               1
#define LV_USE_TABLE                0
#define LV_USE_TABVIEW              0
#define LV_USE_TEXTAREA             0
#define LV_USE_TILEVIEW             0
#define LV_USE_WIN                  0

/*====================
   THEME / DEMO
 *====================*/

#define LV_USE_THEME_DEFAULT        1
#define LV_USE_THEME_SIMPLE         0

#define LV_USE_DEMO_WIDGETS         0
#define LV_USE_DEMO_MUSIC           0
#define LV_USE_DEMO_BENCHMARK       0

/*====================
   DEBUG MONITOR
 *====================*/

#define LV_USE_PERF_MONITOR         0
#define LV_USE_MEM_MONITOR          0
#define LV_USE_SYSMON               0

/*====================
   OTHERS
 *====================*/

/* 绘制缓冲对齐: 4 字节即可(QSPI 是逐字节发送, 无 DMA 对齐要求)。
 * 若以后改成 SPI+DMA, 建议 32 并配合 LV_DRAW_BUF_STRIDE_ALIGN。 */
#define LV_DRAW_BUF_ALIGN           4

/* 静态帧缓冲的对齐属性(数组默认只保证 1 字节对齐, 这里显式 4 字节) */
#if defined(__CC_ARM)
#define LV_ATTRIBUTE_MEM_ALIGN      __align(4)
#elif defined(__ICCARM__)
#define LV_ATTRIBUTE_MEM_ALIGN      _Pragma("data_alignment=4")
#else
#define LV_ATTRIBUTE_MEM_ALIGN      __attribute__((aligned(4)))
#endif

#endif /* LV_CONF_H */
