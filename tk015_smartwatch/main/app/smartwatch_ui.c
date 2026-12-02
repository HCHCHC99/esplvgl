/**
 ****************************************************************************************************
 * @file        smartwatch_ui.c
 * @brief       360x360 智能手表界面：表盘、应用宫格、健康页
 ****************************************************************************************************
 */

#include "smartwatch_ui.h"
#include "app_iface.h"

#include "lvgl.h"
#include <stdio.h>

#define SW_W        360
#define SW_H        360

#define COL_BG      0x000000
#define COL_CARD    0x1c1c1e
#define COL_CARD_2  0x2c2c2e
#define COL_TEXT    0xffffff
#define COL_GRAY    0x8e8e93
#define COL_GREEN   0x30d158
#define COL_RED     0xff453a
#define COL_BLUE    0x0a84ff
#define COL_ORANGE  0xff9f0a

typedef struct
{
    const char *icon;
    const char *name;
    uint32_t color;
} app_item_t;

static const app_item_t s_apps[] = {
    {LV_SYMBOL_SETTINGS, "Settings", COL_GRAY},
    {LV_SYMBOL_AUDIO,    "Music",    COL_ORANGE},
    {LV_SYMBOL_TINT,     "Health",   COL_RED},
    {LV_SYMBOL_GPS,      "Weather",  COL_BLUE},
    {LV_SYMBOL_BELL,     "Alarm",    COL_GREEN},
    {LV_SYMBOL_CALL,     "Phone",    COL_GREEN},
};

static lv_obj_t *s_clock_label;
static lv_obj_t *s_second_label;
static lv_obj_t *s_steps_label;
static lv_obj_t *s_bpm_label;
static lv_obj_t *s_toast_label;
static lv_obj_t *s_ble_status_label;
static lv_obj_t *s_message_label;

static int s_hour = 10;
static int s_minute = 9;
static int s_second = 41;
static int s_steps = 6842;
static int s_bpm = 72;

static lv_obj_t *make_label(lv_obj_t *parent, const char *text,
                            const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    return label;
}

static void style_tile(lv_obj_t *tile)
{
    lv_obj_set_style_bg_color(tile, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(tile, 0, 0);
    lv_obj_set_style_pad_all(tile, 0, 0);
    lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
}

static void create_ring(lv_obj_t *parent, int size, int value, uint32_t color){
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_size(arc, size, size);
    lv_obj_align(arc, LV_ALIGN_CENTER, 0, -4);
    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(arc, 0, 0);

    lv_obj_set_style_arc_width(arc, 10, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_hex(COL_CARD_2), LV_PART_MAIN);

    lv_obj_set_style_arc_width(arc, 10, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, lv_color_hex(color), LV_PART_INDICATOR);

    lv_obj_set_style_bg_opa(arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);

    lv_arc_set_bg_angles(arc, 0, 270);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, value);
}

static void toast_hide_cb(lv_timer_t *timer)
{
    (void)timer;
    if (s_toast_label != NULL)
    {
        lv_obj_add_flag(s_toast_label, LV_OBJ_FLAG_HIDDEN);
    }
}

static void app_click_cb(lv_event_t *e)
{
    const char *name = (const char *)lv_event_get_user_data(e);

    if (s_toast_label == NULL || name == NULL)
    {
        return;
    }

    lv_label_set_text_fmt(s_toast_label, "Opened: %s", name);
    lv_obj_clear_flag(s_toast_label, LV_OBJ_FLAG_HIDDEN);

    lv_timer_t *timer = lv_timer_create(toast_hide_cb, 1200, NULL);
    if (timer != NULL)
    {
        lv_timer_set_repeat_count(timer, 1);
    }
}

static lv_obj_t *create_face(lv_obj_t *tileview)
{
    lv_obj_t *tile = lv_tileview_add_tile(tileview, 0, 0, LV_DIR_HOR);
    style_tile(tile);

    lv_obj_t *weather = make_label(tile, "22° CLEAR", &lv_font_montserrat_14, COL_GRAY);
    lv_obj_align(weather, LV_ALIGN_TOP_LEFT, 16, 10);

    lv_obj_t *status = make_label(tile,
                                 LV_SYMBOL_BLUETOOTH "  " LV_SYMBOL_WIFI "  " LV_SYMBOL_BATTERY_FULL " 78%",
                                 &lv_font_montserrat_14, COL_GRAY);
    lv_obj_align(status, LV_ALIGN_TOP_RIGHT, -14, 10);

    create_ring(tile, 300, 75, COL_GREEN);
    create_ring(tile, 262, 62, COL_RED);
    create_ring(tile, 224, 78, COL_BLUE);

    s_clock_label = make_label(tile, "10:09", &lv_font_montserrat_48, COL_TEXT);
    lv_obj_align(s_clock_label, LV_ALIGN_CENTER, 0, -30);

    s_second_label = make_label(tile, "41", &lv_font_montserrat_18, COL_GREEN);
    lv_obj_align(s_second_label, LV_ALIGN_CENTER, 76, 18);

    lv_obj_t *date = make_label(tile, "WED, DEC 3", &lv_font_montserrat_14, COL_GRAY);
    lv_obj_align(date, LV_ALIGN_CENTER, 0, 22);

    s_steps_label = make_label(tile, "STEPS 6842", &lv_font_montserrat_14, COL_GREEN);
    lv_obj_align(s_steps_label, LV_ALIGN_BOTTOM_LEFT, 20, -12);

    s_bpm_label = make_label(tile, "72 BPM", &lv_font_montserrat_14, COL_RED);
    lv_obj_align(s_bpm_label, LV_ALIGN_BOTTOM_RIGHT, -20, -12);

    return tile;
}

static lv_obj_t *create_apps(lv_obj_t *tileview)
{
    lv_obj_t *tile = lv_tileview_add_tile(tileview, 1, 0, LV_DIR_HOR);
    style_tile(tile);

    lv_obj_t *title = make_label(tile, "APPS", &lv_font_montserrat_18, COL_GRAY);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);

    const lv_coord_t xs[3] = {28, 132, 236};
    const lv_coord_t ys[2] = {72, 188};

    for (int i = 0; i < 6; i++)
    {
        lv_obj_t *btn = lv_button_create(tile);
        lv_obj_set_size(btn, 80, 80);
        lv_obj_set_style_radius(btn, 40, 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COL_CARD), 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COL_CARD_2), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_set_pos(btn, xs[i % 3], ys[i / 3]);

        lv_obj_t *icon = make_label(btn, s_apps[i].icon, &lv_font_montserrat_28, s_apps[i].color);
        lv_obj_center(icon);

        lv_obj_add_event_cb(btn, app_click_cb, LV_EVENT_CLICKED, (void *)s_apps[i].name);

        lv_obj_t *name = make_label(tile, s_apps[i].name, &lv_font_montserrat_12, COL_GRAY);
        lv_obj_align_to(name, btn, LV_ALIGN_OUT_BOTTOM_MID, 0, 6);
    }

    s_toast_label = make_label(tile, "", &lv_font_montserrat_14, COL_TEXT);
    lv_obj_set_style_bg_color(s_toast_label, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(s_toast_label, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_toast_label, 12, 0);
    lv_obj_set_style_pad_all(s_toast_label, 8, 0);
    lv_obj_align(s_toast_label, LV_ALIGN_BOTTOM_MID, 0, -14);
    lv_obj_add_flag(s_toast_label, LV_OBJ_FLAG_HIDDEN);

    return tile;
}

static lv_obj_t *create_stat_card(lv_obj_t *tile, lv_coord_t y,
                                  const char *title, const char *value, uint32_t color)
{
    lv_obj_t *card = lv_obj_create(tile);
    lv_obj_set_size(card, 300, 68);
    lv_obj_set_pos(card, 30, y);
    lv_obj_set_style_bg_color(card, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *t = make_label(card, title, &lv_font_montserrat_12, COL_GRAY);
    lv_obj_set_pos(t, 18, 10);

    lv_obj_t *v = make_label(card, value, &lv_font_montserrat_28, color);
    lv_obj_set_pos(v, 18, 26);

    return v;
}

static lv_obj_t *create_health(lv_obj_t *tileview)
{
    lv_obj_t *tile = lv_tileview_add_tile(tileview, 2, 0, LV_DIR_HOR);
    style_tile(tile);

    lv_obj_t *title = make_label(tile, "HEALTH", &lv_font_montserrat_18, COL_GRAY);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);

    create_stat_card(tile, 55, "HEART RATE", "72 BPM", COL_RED);
    create_stat_card(tile, 135, "STEPS", "6,842", COL_GREEN);
    create_stat_card(tile, 215, "SLEEP", "7h 32m", COL_BLUE);

    lv_obj_t *hint = make_label(tile, "swipe left / right", &lv_font_montserrat_12, COL_GRAY);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -10);

    return tile;
}

void smartwatch_ui_set_ble_status(bool connected)
{
    if (s_ble_status_label == NULL)
    {
        return;
    }

    lv_label_set_text(s_ble_status_label,
                      connected ? "BLE: CONNECTED" : "BLE: DISCONNECTED");
    lv_obj_set_style_text_color(s_ble_status_label,
                                lv_color_hex(connected ? COL_GREEN : COL_GRAY), 0);
}

void smartwatch_ui_set_message(const char *text)
{
    if (s_message_label == NULL)
    {
        return;
    }

    lv_label_set_text(s_message_label,
                      (text != NULL && text[0] != '\0') ? text : "No messages yet");
}

static void reply_click_cb(lv_event_t *e)
{
    const char *text = (const char *)lv_event_get_user_data(e);

    if (text == NULL)
    {
        return;
    }

    app_ble_send_text(text);

    if (s_message_label != NULL)
    {
        lv_label_set_text_fmt(s_message_label, "Sent: %s", text);
    }
}

static lv_obj_t *create_messages(lv_obj_t *tileview)
{
    lv_obj_t *tile = lv_tileview_add_tile(tileview, 3, 0, LV_DIR_HOR);
    style_tile(tile);

    lv_obj_t *title = make_label(tile, "MESSAGES", &lv_font_montserrat_18, COL_GRAY);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);

    s_ble_status_label = make_label(tile, "BLE: DISCONNECTED", &lv_font_montserrat_14, COL_GRAY);
    lv_obj_align(s_ble_status_label, LV_ALIGN_TOP_MID, 0, 45);

    lv_obj_t *card = lv_obj_create(tile);
    lv_obj_set_size(card, 320, 130);
    lv_obj_set_pos(card, 20, 72);
    lv_obj_set_style_bg_color(card, lv_color_hex(COL_CARD), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_style_pad_all(card, 12, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_CLICKABLE);

    s_message_label = make_label(card, "No messages yet", &lv_font_montserrat_16, COL_TEXT);
    lv_obj_set_width(s_message_label, 290);
    lv_label_set_long_mode(s_message_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_pos(s_message_label, 0, 0);

    const char *replies[3] = {"OK", "RECEIVED", "LATER"};
    const lv_coord_t xs[3] = {20, 132, 244};

    for (int i = 0; i < 3; i++)
    {
        lv_obj_t *btn = lv_button_create(tile);
        lv_obj_set_size(btn, 96, 44);
        lv_obj_set_pos(btn, xs[i], 218);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COL_CARD), 0);
        lv_obj_set_style_bg_color(btn, lv_color_hex(COL_CARD_2), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(btn, 0, 0);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_set_style_radius(btn, 12, 0);
        lv_obj_add_event_cb(btn, reply_click_cb, LV_EVENT_CLICKED, (void *)replies[i]);

        lv_obj_t *label = make_label(btn, replies[i], &lv_font_montserrat_14, COL_TEXT);
        lv_obj_center(label);
    }

    lv_obj_t *hint = make_label(tile, "swipe left / right", &lv_font_montserrat_12, COL_GRAY);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -10);

    return tile;
}

static void clock_timer_cb(lv_timer_t *timer)
{
    static int step_tick = 0;
    static int bpm_tick = 0;

    (void)timer;

    s_second++;
    if (s_second >= 60)
    {
        s_second = 0;
        s_minute++;
        if (s_minute >= 60)
        {
            s_minute = 0;
            s_hour = (s_hour + 1) % 24;
        }
    }

    if (s_clock_label != NULL)
    {
        lv_label_set_text_fmt(s_clock_label, "%02d:%02d", s_hour, s_minute);
    }
    if (s_second_label != NULL)
    {
        lv_label_set_text_fmt(s_second_label, "%02d", s_second);
    }

    if (++step_tick >= 5)
    {
        step_tick = 0;
        s_steps += 3;
        if (s_steps_label != NULL)
        {
            lv_label_set_text_fmt(s_steps_label, "STEPS %d", s_steps);
        }
    }

    if (++bpm_tick >= 3)
    {
        bpm_tick = 0;
        s_bpm = 70 + (s_second % 9);
        if (s_bpm_label != NULL)
        {
            lv_label_set_text_fmt(s_bpm_label, "%d BPM", s_bpm);
        }
    }
}

void smartwatch_ui_create(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *tileview = lv_tileview_create(scr);
    lv_obj_set_size(tileview, SW_W, SW_H);
    lv_obj_align(tileview, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(tileview, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_border_width(tileview, 0, 0);
    lv_obj_set_scrollbar_mode(tileview, LV_SCROLLBAR_MODE_OFF);

    create_face(tileview);
    create_apps(tileview);
    create_health(tileview);
    create_messages(tileview);

    lv_timer_create(clock_timer_cb, 1000, NULL);
}
