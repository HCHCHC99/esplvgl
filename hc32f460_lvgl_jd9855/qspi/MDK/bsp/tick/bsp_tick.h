/**
 *******************************************************************************
 * @file  bsp/tick/bsp_tick.h
 * @brief SysTick 1ms 时基（给 lv_tick_set_cb 用）。
 *******************************************************************************
 */
#ifndef BSP_TICK_H
#define BSP_TICK_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

void bsp_tick_init(void);
uint32_t bsp_tick_get_ms(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_TICK_H */
