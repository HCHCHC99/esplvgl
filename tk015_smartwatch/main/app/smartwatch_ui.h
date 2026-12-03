#ifndef SMARTWATCH_UI_H
#define SMARTWATCH_UI_H

#include <stdbool.h>
#include <stdint.h>

void smartwatch_ui_create(void);
void smartwatch_ui_set_ble_status(bool connected);

void smartwatch_ui_handle_conv(const char *id, const char *name, const char *last,
                               uint16_t unread, uint32_t ts);
void smartwatch_ui_handle_msg(const char *id, const char *conv, const char *from,
                              const char *text, uint32_t ts, bool history);
void smartwatch_ui_handle_sync_end(uint32_t last_id);
void smartwatch_ui_handle_hist_end(void);
void smartwatch_ui_handle_hint(void);

#endif
