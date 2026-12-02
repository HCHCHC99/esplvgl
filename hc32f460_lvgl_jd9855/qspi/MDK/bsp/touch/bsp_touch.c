/**
 *******************************************************************************
 * @file  bsp/touch/bsp_touch.c
 * @brief CST820 自电容单点触摸驱动。
 *
 *  ── 硬件 ──────────────────────────────────────────────────────────────
 *    I2C1：SCL = PA0（GPIO_FUNC_49）/ SDA = PA1（GPIO_FUNC_48），400kHz
 *    只有两根线：**没有 RST、没有 INT**
 *      - 复位靠 CST820 自己的上电复位（POR），主控不参与
 *      - 没有中断，只能轮询：每次 lv_timer_handler 读一次（16ms 量级）
 *
 *  ── 寄存器（与厂商 touch_CTP.c 的 Touch_Test() 一致）────────────────
 *    7bit 地址 0x15，从 0x00 连读 8 字节：
 *      0x01  GestureID
 *      0x02  FingerNum
 *      0x03  XposH：bit[7:4] == 0x8 表示有手指按下
 *      0x04  XposL[7:0]
 *      0x05  YposH[3:0]
 *      0x06  YposL[7:0]
 *    按下判据用 (buf[3] & 0xF0) == 0x80，不用 FingerNum
 *    （部分固件抬手后 0x02 不清零，会误报按住）。
 *
 *  ── I2C 事务 ──────────────────────────────────────────────────────────
 *    时序与 DDL 官方 i2c_master_polling 示例一致，另外加了
 *    "9 个时钟 + STOP" 的总线解锁：没有 RST 脚时，上电瞬间从机把 SDA
 *    拉死导致主机第一步就 NACK，只能靠软件把总线顶出来。
 *******************************************************************************
 */

#include "bsp_touch.h"
#include "hc32_ll.h"

/* CST820 寄存器与事务参数 */
enum {
    CST_REG_REPORT  = 0x00,     /* 状态块起始 */
    CST_REG_CHIP_ID = 0xA7,
    CST_READ_LEN    = 8,        /* 0x00 ~ 0x07，厂商一次读 8B */
    CST_RETRY       = 3
};

/*******************************************************************************
 * 内部: 引脚与延时
 ******************************************************************************/
/* SCL/SDA 交给 I2C1 外设（FUNC_49 / FUNC_48，功能组 1） */
static void touch_pin_to_i2c(void)
{
    GPIO_SetFunc(GPIO_PORT_A, GPIO_PIN_00, GPIO_FUNC_49);
    GPIO_SetFunc(GPIO_PORT_A, GPIO_PIN_01, GPIO_FUNC_48);
}

/* 总线恢复时临时当开漏 GPIO 用 */
static void touch_pin_to_gpio(void)
{
    stc_gpio_init_t gpio;

    (void)GPIO_StructInit(&gpio);
    gpio.u16PinDir        = PIN_DIR_OUT;
    gpio.u16PinOutputType = PIN_OUT_TYPE_NMOS;   /* 开漏，I2C 必须 */
    gpio.u16PinDrv        = PIN_HIGH_DRV;
    gpio.u16PinState      = PIN_STAT_SET;        /* 释放总线（高） */
    gpio.u16Latch         = PIN_LATCH_ON;
    gpio.u16PullUp        = PIN_PU_ON;           /* 内部上拉兜底 */
    (void)GPIO_Init(GPIO_PORT_A, GPIO_PIN_00, &gpio);
    (void)GPIO_Init(GPIO_PORT_A, GPIO_PIN_01, &gpio);
}

/* 几个微秒的短延时（200MHz 下 300 次循环约 4~6us），只用于总线恢复 */
static void touch_delay_us(void)
{
    volatile uint32_t i;
    for (i = 0UL; i < 300UL; i++) {
        ;
    }
}

/*******************************************************************************
 * 内部: 总线解锁
 ******************************************************************************/
/**
 * @brief 从机把 SDA 拉死时，打 9 个 SCL 把它顶出来，再补一个 STOP。
 *        没有 RST 脚的板子，这是唯一能救总线的办法。
 */
static void touch_bus_recover(void)
{
    uint8_t i;

    /* 主循环里可能已经 LL_PERIPH_WP 锁了 GPIO，这里临时解锁才能改引脚功能 */
    LL_PERIPH_WE(LL_PERIPH_GPIO);

    I2C_Cmd(CM_I2C1, DISABLE);
    touch_pin_to_gpio();

    for (i = 0U; i < 9U; i++) {
        GPIO_ResetPins(GPIO_PORT_A, GPIO_PIN_00);
        touch_delay_us();
        GPIO_SetPins(GPIO_PORT_A, GPIO_PIN_00);
        touch_delay_us();
    }

    /* STOP：SCL 高时 SDA 由低变高 */
    GPIO_ResetPins(GPIO_PORT_A, GPIO_PIN_01);
    touch_delay_us();
    GPIO_SetPins(GPIO_PORT_A, GPIO_PIN_00);
    touch_delay_us();
    GPIO_SetPins(GPIO_PORT_A, GPIO_PIN_01);
    touch_delay_us();

    touch_pin_to_i2c();
    I2C_Cmd(CM_I2C1, ENABLE);           /* 恢复复用后重新使能外设 */

    LL_PERIPH_WP(LL_PERIPH_GPIO);       /* 恢复原来的写保护状态 */
}

/*******************************************************************************
 * 内部: I2C 基本事务
 ******************************************************************************/
/**
 * @brief 读连续寄存器：Start -> Addr(W) -> Reg -> Restart -> Addr(R) -> Data... -> Stop
 */
static int32_t touch_i2c_read_reg(uint8_t reg, uint8_t *buf, uint32_t len)
{
    int32_t ret;

    ret = I2C_Start(CM_I2C1, 0x40000UL);
    if (LL_OK == ret) {
        ret = I2C_TransAddr(CM_I2C1, 0x15U, I2C_DIR_TX, 0x40000UL);
    }
    if (LL_OK == ret) {
        ret = I2C_TransData(CM_I2C1, &reg, 1UL, 0x40000UL);
    }
    if (LL_OK == ret) {
        ret = I2C_Restart(CM_I2C1, 0x40000UL);
    }
    if (LL_OK == ret) {
        ret = I2C_TransAddr(CM_I2C1, 0x15U, I2C_DIR_RX, 0x40000UL);
    }
    if (LL_OK == ret) {
        if (1UL == len) {
            I2C_AckConfig(CM_I2C1, I2C_NACK);
        }
        ret = I2C_MasterReceiveDataAndStop(CM_I2C1, buf, len, 0x40000UL);
        I2C_AckConfig(CM_I2C1, I2C_ACK);
    }

    if (LL_OK != ret) {
        (void)I2C_Stop(CM_I2C1, 0x40000UL);
    }

    return ret;
}

/**
 * @brief 带重试 + 自动总线解锁的读。
 */
static int32_t touch_read_reg_retry(uint8_t reg, uint8_t *buf, uint32_t len)
{
    int32_t ret = LL_ERR;
    uint8_t n;

    for (n = 0U; n < CST_RETRY; n++) {
        ret = touch_i2c_read_reg(reg, buf, len);
        if (LL_OK == ret) {
            return LL_OK;
        }
        /* 第一次失败先软件解锁总线，后面几次只等一会儿再试 */
        if (0U == n) {
            touch_bus_recover();
        } else {
            DDL_DelayMS(2U);
        }
    }

    return ret;
}

/*******************************************************************************
 * 对外接口
 ******************************************************************************/
int32_t touch_read_id(uint8_t *id)
{
    if (NULL == id) {
        return -1;
    }
    return touch_read_reg_retry((uint8_t)CST_REG_CHIP_ID, id, 1UL);
}

/**
 * @brief 初始化 I2C1 与 CST820。
 *
 * 本板无 RST/INT，所以没有任何 GPIO 复位动作；上电靠 CST820 内部 POR，
 * 如果 I2C 一直不通，先量 SCL/SDA 上拉（通常 4.7k）和 PA0/PA1 是否焊好。
 */
int32_t touch_init(void)
{
    stc_i2c_init_t i2c;
    float32_t fErr;
    uint8_t id = 0U;
    int32_t ret;

    /* 1. 引脚复用 */
    touch_pin_to_i2c();

    /* 2. 时钟 + 外设初始化：400kHz，PCLK3=50MHz -> /2 = 25MHz 基准 */
    FCG_Fcg1PeriphClockCmd(FCG1_PERIPH_I2C1, ENABLE);
    (void)I2C_DeInit(CM_I2C1);
    (void)I2C_StructInit(&i2c);
    i2c.u32ClockDiv = I2C_CLK_DIV2;
    i2c.u32Baudrate = 400000UL;
    i2c.u32SclTime  = 3UL;
    ret = I2C_Init(CM_I2C1, &i2c, &fErr);
    if (LL_OK != ret) {
        return -1;                      /* 波特率算不出来（时钟不对） */
    }
    I2C_BusWaitCmd(CM_I2C1, ENABLE);
    I2C_Cmd(CM_I2C1, ENABLE);

    /* 3. 等 CST820 自己的上电复位完成（POR 之后才会应答 I2C） */
    DDL_DelayMS(60U);

    /* 4. 探测 Chip ID。读不到不算致命：有的批次 0xA7 不可读，
     *    只要坐标读得到就是通的，返回 -2 只是提醒检查接线/上拉。 */
    if (LL_OK != touch_read_id(&id)) {
        return -2;
    }

    (void)id;
    return 0;
}

/**
 * @brief 读取一次触摸，返回 1 表示按下。
 *
 * 无 INT 脚，每次调用都走一次 I2C 事务（8 字节，400kHz 下约 0.25ms）。
 * 寄存器布局与按下判据和厂商 Touch_Test() 完全一致：
 *   从 0x00 连读 8 字节，(buf[3] & 0xF0) == 0x80 为按下，
 *   X = ((buf[3] & 0x0F) << 8) | buf[4]，Y = ((buf[5] & 0x0F) << 8) | buf[6]
 *
 * 坐标映射：本屏 360x360、0 度显示，触摸原始坐标直接就是 LVGL 坐标。
 *   ★ 如果实测方向不对，改本函数最后那两行就行：
 *     X 反了 -> *x = LCD_PANEL_W - 1 - raw_x；
 *     Y 反了 -> *y = LCD_PANEL_H - 1 - raw_y；
 *     X/Y 互换 -> *x = raw_y; *y = raw_x;（同时把面板 0x36 改成 90 度）
 */
uint8_t touch_read(uint16_t *x, uint16_t *y)
{
    uint8_t buf[CST_READ_LEN];
    uint16_t raw_x;
    uint16_t raw_y;

    if ((NULL == x) || (NULL == y)) {
        return 0U;
    }

    if (LL_OK != touch_read_reg_retry((uint8_t)CST_REG_REPORT, buf, CST_READ_LEN)) {
        return 0U;
    }

    /* 按下判据与厂商一致：XposH 的高 nibble == 0x8 */
    if (0x80U != (buf[3] & 0xF0U)) {
        return 0U;
    }

    raw_x = (uint16_t)(((uint16_t)(buf[3] & 0x0FU) << 8U) | (uint16_t)buf[4]);
    raw_y = (uint16_t)(((uint16_t)(buf[5] & 0x0FU) << 8U) | (uint16_t)buf[6]);

    *x = raw_x;
    *y = raw_y;

    return 1U;
}

/*******************************************************************************
 * EOF
 ******************************************************************************/
