/**
 ****************************************************************************************************
 * @file        smartwatch_ui.h
 * @brief       360x360 智能手表界面
 ****************************************************************************************************
 */

#ifndef SMARTWATCH_UI_H
#define SMARTWATCH_UI_H

#include <stdbool.h>

void smartwatch_ui_create(void);
void smartwatch_ui_set_ble_status(bool connected);
void smartwatch_ui_set_message(const char *text);

#endif
