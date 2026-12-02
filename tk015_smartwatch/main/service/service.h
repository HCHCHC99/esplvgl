/**
 ****************************************************************************************************
 * @file        service.h
 * @brief       中间层：驱动数据 -> 共享状态 + 事件
 ****************************************************************************************************
 */

#ifndef SERVICE_H
#define SERVICE_H

#include "bsp_iface.h"

void service_init(const bsp_touch_ops_t *touch_ops);
void service_start(void);

#endif
