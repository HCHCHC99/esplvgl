#ifndef __LCD_H__
#define __LCD_H__

#include "hc32_ll.h"

#define QSPI_COMM_1_LINE                ((uint8_t)0U)
#define QSPI_COMM_2_LINE                ((uint8_t)1U)
#define QSPI_COMM_4_LINE                ((uint8_t)2U)

void Lcd_Init(void);
void Qspi_WriteDirectMode(uint32_t u32SelLine, uint8_t *pu8ReadBuf, uint32_t u32Size);


#endif
