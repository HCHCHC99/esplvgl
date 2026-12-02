/**
 *******************************************************************************
 * @file  bsp/tick/bsp_tick.c
 * @brief SysTick 1ms 时基。
 *
 *        DDL 的 hc32_ll_utility.c 已提供 SysTick_Init() / SysTick_IncTick() /
 *        SysTick_GetTick()，但启动文件里的 SysTick_Handler 是空弱定义，
 *        必须在这里自己实现才能真的累加。
 *******************************************************************************
 */

#include "bsp_tick.h"
#include "hc32_ll.h"

void SysTick_Handler(void)
{
    SysTick_IncTick();
}

void bsp_tick_init(void)
{
    /* 1kHz 中断 => 每 tick 1ms。失败说明 SystemCoreClock 异常 */
    (void)SysTick_Init(1000U);
}

uint32_t bsp_tick_get_ms(void)
{
    return SysTick_GetTick();
}

/*******************************************************************************
 * EOF
 ******************************************************************************/
