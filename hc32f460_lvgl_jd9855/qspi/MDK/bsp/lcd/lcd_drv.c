#include "lcd_drv.h"

//Port Config
static void App_PortCfg(void)
{
    /* GPIO initialize */
    stc_gpio_init_t stcGpioInit;
    /* PB1 set to GPIO-Output */
    (void)GPIO_StructInit(&stcGpioInit);
	stcGpioInit.u16PinState = PIN_SET;
    stcGpioInit.u16PinDir = PIN_DIR_OUT;
    stcGpioInit.u16PinAttr = PIN_ATTR_DIGITAL;
    (void)GPIO_Init(GPIO_PORT_B, GPIO_PIN_01, &stcGpioInit);

    GPIO_SetFunc(GPIO_PORT_B,GPIO_PIN_02,GPIO_FUNC_7);//QSPI-QSIO3
    
    GPIO_SetFunc(GPIO_PORT_B,GPIO_PIN_10,GPIO_FUNC_7);//QSPI-QSIO2
    
    GPIO_SetFunc(GPIO_PORT_B,GPIO_PIN_12,GPIO_FUNC_7);//QSPI-QSIO1
    
    GPIO_SetFunc(GPIO_PORT_B,GPIO_PIN_13,GPIO_FUNC_7);//QSPI-QSIO0
    
    GPIO_SetFunc(GPIO_PORT_B,GPIO_PIN_14,GPIO_FUNC_7);//QSPI-QSCK
    
}

//QSPI Config
static void App_QSPICfg(void)
{
    /* USER CODE BEGIN QSPI 0 */

    /* USER CODE END QSPI 0 */
    stc_qspi_init_t stcQspiInit;

    FCG_Fcg1PeriphClockCmd(FCG1_PERIPH_QSPI, ENABLE);
    (void)QSPI_StructInit(&stcQspiInit);
    /* ★ QSCK 速率就改这一行：QSPI_CLK_DIV10 = HCLK(200M)/10 = 20MHz。
     *   基准是 HCLK 不是 PCLK1，按 PCLK1 算会严重超频。
     *   可选 QSPI_CLK_DIV2 ~ QSPI_CLK_DIV64；走线是排针/杜邦线时先降到
     *   QSPI_CLK_DIV25（8MHz）排错，稳了再往上提。 */
    stcQspiInit.u32ClockDiv       = QSPI_CLK_DIV4;
    stcQspiInit.u32ReadMode       = QSPI_RD_MD_CUSTOM_STANDARD_RD;
    stcQspiInit.u32PrefetchMode   = QSPI_PREFETCH_MD_EDGE_STOP;
    stcQspiInit.u32DummyCycle     = QSPI_DUMMY_CYCLE6;
    stcQspiInit.u32AddrWidth      = QSPI_ADDR_WIDTH_24BIT;
    stcQspiInit.u32SetupTime      = QSPI_QSSN_SETUP_ADVANCE_QSCK0P5;
    stcQspiInit.u32ReleaseTime    = QSPI_QSSN_RELEASE_DELAY_QSCK0P5;
    stcQspiInit.u32IntervalTime   = QSPI_QSSN_INTERVAL_QSCK2;
    (void)QSPI_Init(&stcQspiInit);
}

void Lcd_Init(void){
	App_PortCfg();
	App_QSPICfg();
}

void Qspi_WriteDirectMode(uint32_t u32SelLine, uint8_t *pu8WriteBuf, uint32_t u32Size)
{
    uint32_t u32Count;
    stc_qspi_custom_mode_t stcQspiCustomMode;

    if ((NULL != pu8WriteBuf) && (u32Size != 0U)) {
        stcQspiCustomMode.u32InstrProtocol = u32SelLine << QSPI_CR_IPRSL_POS;
        stcQspiCustomMode.u32AddrProtocol  = u32SelLine << QSPI_CR_APRSL_POS;;
        stcQspiCustomMode.u32DataProtocol  = u32SelLine << QSPI_CR_DPRSL_POS;;
        stcQspiCustomMode.u8InstrCode = 0U;
        (void)QSPI_CustomReadConfig(&stcQspiCustomMode);

        for (u32Count = 0UL; u32Count < u32Size; u32Count++) {
            /* 每写一个字节前等上一个字节移位完成（SR.BUSY=0）。
             * 原来只在整段结束后等一次 BUSY：命令段几字节看不出问题，
             * 但连续几百 KB 的像素流会覆盖未发完的字节，表现为斜纹/花屏。 */
            while (SET == QSPI_GetStatus(QSPI_FLAG_DIRECT_COMM_BUSY)) {
                ;
            }
            QSPI_WriteDirectCommValue(pu8WriteBuf[u32Count]);
        }
        while (SET == QSPI_GetStatus(QSPI_FLAG_DIRECT_COMM_BUSY)) {
            ;
        }
    }
}
