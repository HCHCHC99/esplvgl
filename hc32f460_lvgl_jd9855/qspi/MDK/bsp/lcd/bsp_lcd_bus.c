/**
 *******************************************************************************
 * @file  bsp/lcd/bsp_lcd_bus.c
 * @brief 显示总线：HC32F460 QSPI 直连通信模式（DCOM）+ 1-4-4 帧。
 *
 *  ── 帧结构为什么是这样 ────────────────────────────────────────────────
 *  厂商"模拟 QSPI"例程 WriteComm() 的时序逐拍数下来是：
 *      CS↓  0x38 单线 8 拍
 *           {0x00}   四线 2 拍
 *           {CMD}    四线 2 拍
 *           {0x00}   四线 2 拍        <- 这 3 个字节就是 24bit "地址"
 *           参数...  四线
 *      CS↑
 *  即 指令 1 线（8 拍）+ 地址 24bit 四线（6 拍）+ 数据 四线。
 *  少一格或把地址段按单线发，屏收到的是错位字节流，现象是"完全没反应"。
 *
 *  ── 与 lcd_drv.c 的分工 ───────────────────────────────────────────────
 *  lcd_drv.c: 引脚复用 + QSPI 参数 + 时钟分频（用户已调好的部分）
 *  本文件   : 帧格式、CS 时序、逐字节限速、小端 -> MSB first 交换
 *
 *  每写一个字节前等 SR.BUSY 清零是关键：直连模式下 DCOM 写入不排队，
 *  像素流若不等上一个字节移完，会覆盖未发完的数据（斜纹/花屏）。
 *
 *  ── 性能 ──────────────────────────────────────────────────────────────
 *  四线 8bit = 2 个 QSCK；20MHz 下 100ns/字节 = 10MB/s，
 *  整屏 259200B ≈ 26ms（约 38fps），CPU 的"等空闲 + 写 DCOM"刚好追平总线。
 *******************************************************************************
 */

#include "bsp_lcd.h"
#include "lcd_drv.h"            /* Lcd_Init / QSPI_COMM_x_LINE */

/* 1-4-4 帧的指令字节（厂商模拟 QSPI 的 opcode） */
enum {
    QSPI_OPCODE   = 0x38,
    QSPI_IDLE_MAX = 0x100000UL      /* 等 BUSY 的兜底循环次数，防死等 */
};

/* 几十纳秒级的短延时：CS 建立/保持用，别用 DDL_DelayMS（最小 1ms） */
static void bus_delay_short(void)
{
    volatile uint32_t n = 32UL;
    while (0UL != n) {
        n--;
    }
}

/* CS 由 GPIO 手动控制：DCOM 模式下 QSPI 外设不管理 QSSN */
static void cs_low(void)
{
    GPIO_ResetPins(GPIO_PORT_B, GPIO_PIN_01);
}

static void cs_high(void)
{
    GPIO_SetPins(GPIO_PORT_B, GPIO_PIN_01);
}

static uint8_t qspi_busy(void)
{
    return (0UL != (CM_QSPI->SR & QSPI_SR_BUSY)) ? 1U : 0U;
}

/* 等上一个字节真正移位完成 */
static void qspi_wait_idle(void)
{
    uint32_t guard = QSPI_IDLE_MAX;

    while ((0U != qspi_busy()) && (0UL != guard)) {
        guard--;
    }
}

/**
 * @brief 切换相位线宽（1 线 / 4 线）。
 *
 * QSPI_CustomReadConfig 只改 CR 的 IPRSL/APRSL/DPRSL，不动 DCOME，
 * 所以换挡不会退出直连模式。必须在总线空闲时改，否则会截断正在发的字节。
 */
static void qspi_phase(uint32_t line)
{
    stc_qspi_custom_mode_t mode;

    qspi_wait_idle();

    mode.u32InstrProtocol = line << QSPI_CR_IPRSL_POS;
    mode.u32AddrProtocol  = line << QSPI_CR_APRSL_POS;
    mode.u32DataProtocol  = line << QSPI_CR_DPRSL_POS;
    mode.u8InstrCode      = 0U;
    (void)QSPI_CustomReadConfig(&mode);
}

/* 写一个字节：等空闲 -> 写 DCOM */
static void qspi_put(uint8_t byte)
{
    qspi_wait_idle();
    CM_QSPI->DCOM = (uint32_t)byte;
}

static void qspi_put_buf(const uint8_t *buf, uint32_t len)
{
    uint32_t i;

    for (i = 0UL; i < len; i++) {
        qspi_put(buf[i]);
    }
}

/*******************************************************************************
 * 帧边界
 ******************************************************************************/
static void frame_begin(void)
{
    qspi_wait_idle();
    cs_low();
    //bus_delay_short();
}

static void frame_end(void)
{
    qspi_wait_idle();
    //bus_delay_short();
    cs_high();
    //bus_delay_short();
}

/**
 * @brief 命令帧：0x38(1 线) + {0x00,CMD,0x00}(4 线) + 参数(4 线)
 */
static void send_cmd_frame(uint8_t cmd, const uint8_t *param, uint32_t len)
{
    uint8_t addr[3];

    addr[0] = 0x00U;
    addr[1] = cmd;
    addr[2] = 0x00U;

    frame_begin();

    qspi_phase(QSPI_COMM_1_LINE);
    qspi_put((uint8_t)QSPI_OPCODE);

    qspi_phase(QSPI_COMM_4_LINE);
    qspi_put_buf(addr, 3UL);
    if ((NULL != param) && (0UL != len)) {
        qspi_put_buf(param, len);
    }

    frame_end();
}

/*******************************************************************************
 * 对外接口
 ******************************************************************************/
void lcd_bus_init(void)
{
    stc_gpio_init_t gpio;

    /* 1. CS 先给高（未选中），避免上电毛刺被屏当成一帧 */
    (void)GPIO_StructInit(&gpio);
    gpio.u16PinDir   = PIN_DIR_OUT;
    gpio.u16PinDrv   = PIN_HIGH_DRV;
    gpio.u16PinState = PIN_STAT_SET;
    (void)GPIO_Init(GPIO_PORT_B, GPIO_PIN_01, &gpio);
    cs_high();

    /* 2. 用户驱动：引脚复用 + QSPI 参数 */
    Lcd_Init();

    /* 3. Lcd_Init 会重配 PB1，这里再摆回"未选中" */
    cs_high();
    //bus_delay_short();

    /* 4. 进直连通信模式。官方 qspi_custom_mode 例程也是直接置 DCOME，
     *    不用 QSPI_EnterDirectCommMode()（它会清 MDSEL，把自定义读模式丢掉） */
    qspi_wait_idle();
    SET_REG32_BIT(CM_QSPI->CR, QSPI_CR_DCOME);
}

void lcd_bus_cmd(uint8_t cmd)
{
    send_cmd_frame(cmd, NULL, 0UL);
}

void lcd_bus_cmd_params(uint8_t cmd, const uint8_t *data, uint32_t len)
{
    if ((NULL == data) || (0UL == len)) {
        send_cmd_frame(cmd, NULL, 0UL);
    } else {
        send_cmd_frame(cmd, data, len);
    }
}

/**
 * @brief 开一个像素流：0x38 + {0x00,0x2C,0x00}，之后保持 CS 有效。
 *        调用前必须已设好窗口（0x2A/0x2B），屏会按窗口自动递增地址。
 */
void lcd_bus_begin_pixels(uint8_t ram_cmd)
{
    uint8_t addr[3];

    addr[0] = 0x00U;
    addr[1] = ram_cmd;
    addr[2] = 0x00U;

    frame_begin();
    qspi_phase(QSPI_COMM_1_LINE);
    qspi_put((uint8_t)QSPI_OPCODE);
    qspi_phase(QSPI_COMM_4_LINE);
    qspi_put_buf(addr, 3UL);
}

/**
 * @brief 推一段 RGB565 像素。
 *
 * LVGL 的 RGB565 是**小端**（低字节在前），屏要 MSB first。
 * 按 512 字节一批做交换再整批写：20MHz 下 512B 要 51us，交换约 5us，
 * 开销可以忽略。
 */
void lcd_bus_send_pixels(const uint8_t *rgb565_le, uint32_t len_byte)
{
    static uint8_t swap[512];
    uint32_t i;

    if ((NULL == rgb565_le) || (0UL == len_byte)) {
        return;
    }
    len_byte &= ~1UL;                   /* 必须是整像素 */

    for (i = 0UL; i < len_byte; i += sizeof(swap)) {
        uint32_t n = len_byte - i;
        uint32_t j;

        if (n > sizeof(swap)) {
            n = sizeof(swap);
        }
        for (j = 0UL; j < n; j += 2UL) {
            swap[j]        = rgb565_le[i + j + 1UL];
            swap[j + 1UL]  = rgb565_le[i + j];
        }
        qspi_put_buf(swap, n);
    }
}

void lcd_bus_end_pixels(void)
{
    frame_end();
}

void lcd_bus_fill(uint8_t ram_cmd, uint16_t rgb565, uint32_t pixel_cnt)
{
    static uint8_t line[512];           /* 256 像素，已是 MSB first */
    uint32_t i;

    if (0UL == pixel_cnt) {
        return;
    }

    for (i = 0UL; i < sizeof(line); i += 2UL) {
        line[i]        = (uint8_t)(rgb565 >> 8U);
        line[i + 1UL]  = (uint8_t)(rgb565 & 0xFFU);
    }

    lcd_bus_begin_pixels(ram_cmd);
    while (pixel_cnt > 0UL) {
        uint32_t n = (pixel_cnt > 256UL) ? 256UL : pixel_cnt;

        qspi_put_buf(line, n * 2UL);
        pixel_cnt -= n;
    }
    lcd_bus_end_pixels();
}

/**
 * @brief 当前 QSCK = HCLK / DIV（DIV 字段 = 分频 - 1）。
 *        基准是 HCLK 而不是 PCLK，按 PCLK 算会得出错误结论。
 */
uint32_t lcd_bus_sck_hz(void)
{
    uint32_t div = ((CM_QSPI->CR & QSPI_CR_DIV) >> QSPI_CR_DIV_POS) + 1UL;

    return SystemCoreClock / div;
}

/*******************************************************************************
 * EOF
 ******************************************************************************/
