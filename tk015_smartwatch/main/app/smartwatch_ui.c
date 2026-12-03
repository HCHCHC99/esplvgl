/**
 ****************************************************************************************************
 * @file        smartwatch_ui.c
 * @brief       手表 UI：会话列表 + 聊天页 + BLE 主动同步
 ****************************************************************************************************
 */

#include "smartwatch_ui.h"
#include "app_iface.h"
#include "config.h"

#include "lvgl.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_CONVS           (6)
#define MAX_BUBBLES         (30)
#define SYNC_PERIOD_MS      (10000)
#define SW_W                (360)
#define SW_H                (360)

#define COL_BG              (0x0B0F14)
#define COL_CARD            (0x161C24)
#define COL_CARD_2          (0x222B36)
#define COL_TEXT            (0xEAF2F8)
#define COL_GRAY            (0x8A97A5)
#define COL_GREEN           (0x35D07F)
#define COL_RED             (0xFF5A5A)

typedef struct
{
    char id[24];
    char name[32];
    char last[64];
    uint16_t unread;
    uint32_t last_id;
    uint32_t ts;
} conv_t;

static conv_t s_convs[MAX_CONVS];
static int s_conv_count = 0;
static uint32_t s_last_sync_id = 0;
static bool s_ble_connected = false;
static char s_active_conv[24] = {0};

static lv_obj_t *s_root = NULL;
static lv_obj_t *s_list_view = NULL;
static lv_obj_t *s_chat_view = NULL;
static lv_obj_t *s_conv_list = NULL;
static lv_obj_t *s_chat_list = NULL;
static lv_obj_t *s_chat_name = NULL;
static lv_obj_t *s_ble_status = NULL;
static lv_obj_t *s_ble_log = NULL;
static lv_obj_t *s_chat_loading = NULL;

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, (text != NULL) ? text : "");
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static conv_t *find_conv(const char *id)
{
    if (id == NULL)
    {
        return NULL;
    }

    for (int i = 0; i < s_conv_count; i++)
    {
        if (strcmp(s_convs[i].id, id) == 0)
        {
            return &s_convs[i];
        }
    }

    return NULL;
}

static conv_t *get_or_create_conv(const char *id)
{
    conv_t *c = find_conv(id);
    if (c != NULL)
    {
        return c;
    }

    if (s_conv_count < MAX_CONVS)
    {
        c = &s_convs[s_conv_count++];
    }
    else
    {
        c = &s_convs[MAX_CONVS - 1];
    }

    memset(c, 0, sizeof(*c));
    strncpy(c->id, id, sizeof(c->id) - 1);
    return c;
}

static bool send_json(const char *fmt, ...)
{
    char buf[192];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    return app_ble_send_text(buf);
}

static void send_sync(void)
{
    if (!s_ble_connected)
    {
        return;
    }

    send_json("{\"t\":\"sync\",\"since\":%u}", (unsigned)s_last_sync_id);
}

static void sync_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    send_sync();
}

static lv_obj_t *s_heartbeat = NULL;
static uint32_t s_heartbeat_sec = 0;
static uint16_t s_zoom_applied = 256;

static void update_status_label(void)
{
    if (s_heartbeat != NULL)
    {
        lv_label_set_text_fmt(s_heartbeat, "T+%u %u.%02ux",
                              (unsigned)s_heartbeat_sec,
                              (unsigned)(s_zoom_applied / 256),
                              (unsigned)((s_zoom_applied % 256) * 100 / 256));
    }
}

static void heartbeat_timer_cb(lv_timer_t *timer)
{
    (void)timer;

    s_heartbeat_sec++;
    update_status_label();
}

static void zoom_timer_cb(lv_timer_t *timer)
{
    app_touch_state_t state;

    (void)timer;

    app_state_get_touch(&state);

    if (s_root == NULL || state.zoom == s_zoom_applied)
    {
        return;
    }

    /* 只在手势结束后应用一次，避免连续变换导致卡死 */
    s_zoom_applied = state.zoom;
    lv_obj_set_style_transform_scale(s_root, (int32_t)s_zoom_applied, 0);
    update_status_label();
}

static void conv_click_cb(lv_event_t *e);
static void open_chat(const char *id);

static void rebuild_conv_list(void)
{
    if (s_conv_list == NULL)
    {
        return;
    }

    lv_obj_clean(s_conv_list);

    if (s_conv_count == 0)
    {
        lv_obj_t *empty = make_label(s_conv_list, "No conversations", &lv_font_montserrat_16, COL_GRAY);
        lv_obj_set_style_pad_top(empty, 20, 0);
        return;
    }

    for (int i = 0; i < s_conv_count; i++)
    {
        conv_t *c = &s_convs[i];

        lv_obj_t *row = lv_obj_create(s_conv_list);
        lv_obj_set_size(row, 200, 54);
        lv_obj_set_style_bg_color(row, lv_color_hex(COL_CARD), 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_pad_all(row, 8, 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(row, conv_click_cb, LV_EVENT_CLICKED, (void *)c->id);

        lv_obj_t *name = make_label(row, c->name[0] ? c->name : c->id,
                                    &lv_font_montserrat_16, COL_TEXT);
        lv_obj_set_width(name, 150);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 0, 0);

        lv_obj_t *last = make_label(row, c->last[0] ? c->last : "",
                                    &lv_font_montserrat_12, COL_GRAY);
        lv_obj_set_width(last, 150);
        lv_label_set_long_mode(last, LV_LABEL_LONG_DOT);
        lv_obj_align(last, LV_ALIGN_BOTTOM_LEFT, 0, 0);

        if (c->unread > 0)
        {
            lv_obj_t *badge = lv_obj_create(row);
            lv_obj_set_size(badge, 22, 22);
            lv_obj_align(badge, LV_ALIGN_RIGHT_MID, 0, 0);
            lv_obj_set_style_bg_color(badge, lv_color_hex(COL_RED), 0);
            lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(badge, 0, 0);
            lv_obj_set_style_radius(badge, 11, 0);
            lv_obj_set_style_pad_all(badge, 0, 0);
            lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);

            char count[8];
            snprintf(count, sizeof(count), "%u", (unsigned)c->unread);
            lv_obj_t *count_label = make_label(badge, count, &lv_font_montserrat_12, 0xFFFFFF);
            lv_obj_center(count_label);
        }
    }
}

static void append_bubble(const char *from, const char *text, bool outgoing)
{
    if (s_chat_list == NULL || text == NULL)
    {
        return;
    }

    if (s_chat_loading != NULL)
    {
        lv_obj_delete(s_chat_loading);
        s_chat_loading = NULL;
    }

    while (lv_obj_get_child_count(s_chat_list) >= MAX_BUBBLES)
    {
        lv_obj_t *old = lv_obj_get_child(s_chat_list, 0);
        if (old == NULL)
        {
            break;
        }
        lv_obj_delete(old);
    }

    lv_obj_t *row = lv_obj_create(s_chat_list);
    lv_obj_set_width(row, 200);
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row,
                          outgoing ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bubble = lv_obj_create(row);
    lv_obj_set_width(bubble, 180);
    lv_obj_set_height(bubble, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(bubble, lv_color_hex(outgoing ? COL_CARD_2 : COL_CARD), 0);
    lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bubble, 0, 0);
    lv_obj_set_style_radius(bubble, 12, 0);
    lv_obj_set_style_pad_all(bubble, 8, 0);
    lv_obj_set_style_pad_row(bubble, 2, 0);
    lv_obj_set_flex_flow(bubble, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(bubble, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(bubble, LV_OBJ_FLAG_SCROLLABLE);

    if (!outgoing && from != NULL && from[0] != '\0')
    {
        make_label(bubble, from, &lv_font_montserrat_12, COL_GRAY);
    }

    lv_obj_t *text_label = make_label(bubble, text, &lv_font_montserrat_14, COL_TEXT);
    lv_obj_set_width(text_label, 160);
    lv_label_set_long_mode(text_label, LV_LABEL_LONG_WRAP);

    lv_obj_scroll_to_view(row, LV_ANIM_ON);
}

static void open_chat(const char *id)
{
    conv_t *c = find_conv(id);
    if (c == NULL)
    {
        return;
    }

    strncpy(s_active_conv, c->id, sizeof(s_active_conv) - 1);
    s_active_conv[sizeof(s_active_conv) - 1] = '\0';

    lv_obj_add_flag(s_list_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_chat_view, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(s_chat_name, c->name[0] ? c->name : c->id);

    lv_obj_clean(s_chat_list);
    s_chat_loading = make_label(s_chat_list, "Loading history...", &lv_font_montserrat_12, COL_GRAY);

    c->unread = 0;

    send_json("{\"t\":\"read\",\"conv\":\"%s\",\"upto\":%u}", c->id, (unsigned)c->last_id);
    send_json("{\"t\":\"hist\",\"conv\":\"%s\",\"before\":%u,\"count\":30}", c->id, (unsigned)c->last_id);
}

static void close_chat(void)
{
    s_active_conv[0] = '\0';
    lv_obj_clean(s_chat_list);
    s_chat_loading = NULL;
    lv_obj_add_flag(s_chat_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_list_view, LV_OBJ_FLAG_HIDDEN);
    rebuild_conv_list();
}

static void conv_click_cb(lv_event_t *e)
{
    const char *id = (const char *)lv_event_get_user_data(e);
    open_chat(id);
}

static void back_click_cb(lv_event_t *e)
{
    (void)e;
    close_chat();
}

static void refresh_click_cb(lv_event_t *e)
{
    (void)e;
    send_sync();
}

static void reply_click_cb(lv_event_t *e)
{
    const char *text = (const char *)lv_event_get_user_data(e);

    if (text == NULL || s_active_conv[0] == '\0')
    {
        return;
    }

    bool ok = send_json("{\"t\":\"reply\",\"conv\":\"%s\",\"text\":\"%s\"}",
                        s_active_conv, text);

    if (ok)
    {
        append_bubble("YOU", text, true);
    }
    else
    {
        append_bubble("SYSTEM", "Send failed, check BLE", false);
    }
}

static void create_list_view(lv_obj_t *scr)
{
    s_list_view = lv_obj_create(scr);
    lv_obj_set_size(s_list_view, SW_W, SW_H);
    lv_obj_set_pos(s_list_view, 0, 0);
    lv_obj_set_style_bg_color(s_list_view, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(s_list_view, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_list_view, 0, 0);
    lv_obj_set_style_pad_all(s_list_view, 0, 0);
    lv_obj_clear_flag(s_list_view, LV_OBJ_FLAG_SCROLLABLE);

    /* 圆形屏安全区：内容集中在屏幕中心约 220x260 的范围内 */
    lv_obj_t *title = make_label(s_list_view, "MESSAGES", &lv_font_montserrat_18, COL_TEXT);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 46);

    s_ble_status = make_label(s_list_view, "BLE: DISCONNECTED", &lv_font_montserrat_12, COL_GRAY);
    lv_obj_align(s_ble_status, LV_ALIGN_TOP_MID, 0, 74);

    lv_obj_t *sync_btn = lv_button_create(s_list_view);
    lv_obj_set_size(sync_btn, 72, 28);
    lv_obj_align(sync_btn, LV_ALIGN_TOP_MID, 0, 96);
    lv_obj_set_style_bg_color(sync_btn, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_color(sync_btn, lv_color_hex(COL_CARD_2), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(sync_btn, 0, 0);
    lv_obj_set_style_radius(sync_btn, 10, 0);
    lv_obj_add_event_cb(sync_btn, refresh_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *sync_label = make_label(sync_btn, "SYNC", &lv_font_montserrat_12, COL_TEXT);
    lv_obj_center(sync_label);

    s_ble_log = make_label(s_list_view, "BLE log: -", &lv_font_montserrat_12, COL_GRAY);
    lv_obj_set_width(s_ble_log, 190);
    lv_label_set_long_mode(s_ble_log, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(s_ble_log, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_ble_log, LV_ALIGN_BOTTOM_MID, 0, -38);

    s_conv_list = lv_obj_create(s_list_view);
    lv_obj_set_size(s_conv_list, 210, 176);
    lv_obj_align(s_conv_list, LV_ALIGN_TOP_MID, 0, 132);
    lv_obj_set_style_bg_opa(s_conv_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_conv_list, 0, 0);
    lv_obj_set_style_pad_all(s_conv_list, 4, 0);
    lv_obj_set_style_pad_row(s_conv_list, 6, 0);
    lv_obj_set_flex_flow(s_conv_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_conv_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(s_conv_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_conv_list, LV_SCROLLBAR_MODE_OFF);

    rebuild_conv_list();
}

static void create_chat_view(lv_obj_t *scr)
{
    s_chat_view = lv_obj_create(scr);
    lv_obj_set_size(s_chat_view, SW_W, SW_H);
    lv_obj_set_pos(s_chat_view, 0, 0);
    lv_obj_set_style_bg_color(s_chat_view, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(s_chat_view, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_chat_view, 0, 0);
    lv_obj_set_style_pad_all(s_chat_view, 0, 0);
    lv_obj_clear_flag(s_chat_view, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_chat_view, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *back = lv_button_create(s_chat_view);
    lv_obj_set_size(back, 34, 30);
    lv_obj_align(back, LV_ALIGN_TOP_LEFT, 84, 44);
    lv_obj_set_style_bg_color(back, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_border_width(back, 0, 0);
    lv_obj_set_style_radius(back, 10, 0);
    lv_obj_add_event_cb(back, back_click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *back_label = make_label(back, "<", &lv_font_montserrat_18, COL_TEXT);
    lv_obj_center(back_label);

    s_chat_name = make_label(s_chat_view, "", &lv_font_montserrat_16, COL_TEXT);
    lv_obj_set_width(s_chat_name, 120);
    lv_obj_set_style_text_align(s_chat_name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_chat_name, LV_ALIGN_TOP_MID, 0, 48);

    s_chat_list = lv_obj_create(s_chat_view);
    lv_obj_set_size(s_chat_list, 210, 198);
    lv_obj_align(s_chat_list, LV_ALIGN_TOP_MID, 0, 88);
    lv_obj_set_style_bg_opa(s_chat_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_chat_list, 0, 0);
    lv_obj_set_style_pad_all(s_chat_list, 4, 0);
    lv_obj_set_style_pad_row(s_chat_list, 6, 0);
    lv_obj_set_flex_flow(s_chat_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_chat_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(s_chat_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_chat_list, LV_SCROLLBAR_MODE_OFF);

    const char *replies[3] = {"OK", "RECV", "LATER"};
    const lv_coord_t xs[3] = {90, 150, 210};

    for (int i = 0; i < 3; i++)
    {
        lv_obj_t *btn = lv_button_create(s_chat_view);
        lv_obj_set_size(btn, 60, 32);
        lv_obj_set_pos(btn, xs[i], 292);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COL_CARD), 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COL_CARD_2), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_set_style_radius(btn, 10, 0);
        lv_obj_add_event_cb(btn, reply_click_cb, LV_EVENT_CLICKED, (void *)replies[i]);

        lv_obj_t *label = make_label(btn, replies[i], &lv_font_montserrat_12, COL_TEXT);
        lv_obj_center(label);
    }

    lv_obj_t *hint = make_label(s_chat_view, "sync every 10s", &lv_font_montserrat_12, COL_GRAY);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -14);
}

void smartwatch_ui_create(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* 所有页面挂在 root 下，双指缩放只作用于 root */
    s_root = lv_obj_create(scr);
    lv_obj_set_size(s_root, SW_W, SW_H);
    lv_obj_set_pos(s_root, 0, 0);
    lv_obj_set_style_bg_opa(s_root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_root, 0, 0);
    lv_obj_set_style_pad_all(s_root, 0, 0);
    lv_obj_clear_flag(s_root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_transform_pivot_x(s_root, SW_W / 2, 0);
    lv_obj_set_style_transform_pivot_y(s_root, SW_H / 2, 0);
    lv_obj_set_style_transform_scale(s_root, s_zoom_applied, 0);

    create_list_view(s_root);
    create_chat_view(s_root);

    /* 心跳数字：每秒 +1，用于判断 UI 是否卡死；放在缩放容器之外 */
    s_heartbeat = make_label(scr, "T+0 1.00x", &lv_font_montserrat_12, COL_GRAY);
    lv_obj_align(s_heartbeat, LV_ALIGN_TOP_MID, 0, 16);

    lv_timer_create(sync_timer_cb, SYNC_PERIOD_MS, NULL);
    lv_timer_create(heartbeat_timer_cb, 1000, NULL);
    lv_timer_create(zoom_timer_cb, 50, NULL);
}

void smartwatch_ui_set_ble_status(bool connected)
{
    s_ble_connected = connected;

    if (s_ble_status != NULL)
    {
        lv_label_set_text(s_ble_status, connected ? "BLE: CONNECTED" : "BLE: DISCONNECTED");
        lv_obj_set_style_text_color(s_ble_status,
                                    lv_color_hex(connected ? COL_GREEN : COL_GRAY), 0);
    }

    if (connected)
    {
        send_sync();
    }
}

void smartwatch_ui_ble_log(const char *prefix, const char *text)
{
    if (s_ble_log == NULL)
    {
        return;
    }

    char buf[128];
    snprintf(buf, sizeof(buf), "%s %s",
             (prefix != NULL) ? prefix : "",
             (text != NULL) ? text : "");
    lv_label_set_text(s_ble_log, buf);
}

void smartwatch_ui_handle_conv(const char *id, const char *name, const char *last,
                               uint16_t unread, uint32_t ts)
{
    if (id == NULL)
    {
        return;
    }

    conv_t *c = get_or_create_conv(id);
    if (name != NULL && name[0] != '\0')
    {
        strncpy(c->name, name, sizeof(c->name) - 1);
    }
    if (last != NULL)
    {
        strncpy(c->last, last, sizeof(c->last) - 1);
    }
    c->unread = unread;
    c->ts = ts;

    if (s_active_conv[0] != '\0' && strcmp(s_active_conv, c->id) == 0)
    {
        c->unread = 0;
    }

    rebuild_conv_list();
}

void smartwatch_ui_handle_msg(const char *id, const char *conv, const char *from,
                              const char *text, uint32_t ts, bool history)
{
    if (conv == NULL || text == NULL)
    {
        return;
    }

    conv_t *c = get_or_create_conv(conv);
    if (c->name[0] == '\0' && from != NULL)
    {
        strncpy(c->name, from, sizeof(c->name) - 1);
    }

    uint32_t msg_id = (id != NULL) ? (uint32_t)strtoul(id, NULL, 10) : 0;

    if (msg_id >= c->last_id)
    {
        c->last_id = msg_id;
        strncpy(c->last, text, sizeof(c->last) - 1);
        c->ts = ts;
    }

    bool active = (s_active_conv[0] != '\0' && strcmp(s_active_conv, c->id) == 0);

    if (active)
    {
        append_bubble((from != NULL && from[0] != '\0') ? from : c->name, text, false);
        c->unread = 0;

        if (!history && msg_id > 0)
        {
            send_json("{\"t\":\"read\",\"conv\":\"%s\",\"upto\":%u}",
                      c->id, (unsigned)msg_id);
        }
    }
    else if (!history)
    {
        c->unread++;
    }

    rebuild_conv_list();
}

void smartwatch_ui_handle_sync_end(uint32_t last_id)
{
    if (last_id > s_last_sync_id)
    {
        s_last_sync_id = last_id;
    }
}

void smartwatch_ui_handle_hist_end(void)
{
    if (s_chat_loading != NULL)
    {
        lv_obj_delete(s_chat_loading);
        s_chat_loading = NULL;
    }
}

void smartwatch_ui_handle_hint(void)
{
    send_sync();
}
