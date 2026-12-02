/**
 ****************************************************************************************************
 * @file        flappy_bird.c
 * @brief       Flappy Bird 触摸版 (LVGL 8.4)
 * @note        点击屏幕任意位置扇翅膀; 触摸层放在最上层, 并取消了GT911的采样节流, 保证点击跟手
 ****************************************************************************************************
 */

#include "flappy_bird.h"
#include "lvgl.h"
#include "esp_random.h"
#include "esp_log.h"
#include <math.h>

#define TAG             "FLAPPY"

#define TICK_MS         30
#define GROUND_H        64
#define BIRD_W          38
#define BIRD_H          34
#define PIPE_CAP_H      24
#define PIPE_NUM        3

#define GRAVITY         0.38f
#define FLAP_VY         (-6.2f)
#define MAX_VY          8.0f
#define TAP_GUARD_MS    70
#define OVER_GUARD_MS   700

enum {
    ST_READY = 0,
    ST_PLAY  = 1,
    ST_OVER  = 2,
};

typedef struct {
    lv_obj_t *top;
    lv_obj_t *bottom;
    lv_obj_t *top_cap;
    lv_obj_t *bottom_cap;
    float x;
    int gap_y;
    bool scored;
} pipe_t;

static lv_obj_t *s_bird;
static lv_obj_t *s_score_label;
static lv_obj_t *s_hint_box;
static lv_obj_t *s_over_panel;
static lv_obj_t *s_over_score;
static lv_obj_t *s_tap_layer;
static pipe_t s_pipes[PIPE_NUM];

static lv_coord_t s_w, s_h, s_ground_y, s_bird_x;
static int s_pipe_w, s_pipe_gap, s_spacing;
static float s_pipe_speed;
static float s_bird_y, s_bird_vy, s_ready_y;
static int s_score, s_best;
static int s_state;
static uint32_t s_last_tap, s_over_tick;

static void reset_game(void);
static void start_play(void);
static void game_over(void);

static int random_gap(void)
{
    int min_y = 50;
    int max_y = s_ground_y - s_pipe_gap - 50;

    if (max_y < min_y)
    {
        max_y = min_y;
    }
    return min_y + (int)(esp_random() % (uint32_t)(max_y - min_y + 1));
}

static void update_score(void)
{
    lv_label_set_text_fmt(s_score_label, "%d", s_score);
}

static void update_pipe(pipe_t *p)
{
    int top_body_h = p->gap_y - PIPE_CAP_H;
    int bottom_y = p->gap_y + s_pipe_gap;
    int bottom_body_h = s_ground_y - bottom_y - PIPE_CAP_H;

    if (top_body_h < 10)
    {
        top_body_h = 10;
    }
    if (bottom_body_h < 10)
    {
        bottom_body_h = 10;
    }

    lv_obj_set_size(p->top, s_pipe_w, top_body_h);
    lv_obj_set_pos(p->top, (lv_coord_t)p->x, 0);

    lv_obj_set_size(p->top_cap, s_pipe_w + 10, PIPE_CAP_H);
    lv_obj_set_pos(p->top_cap, (lv_coord_t)p->x - 5, p->gap_y - PIPE_CAP_H);

    lv_obj_set_size(p->bottom_cap, s_pipe_w + 10, PIPE_CAP_H);
    lv_obj_set_pos(p->bottom_cap, (lv_coord_t)p->x - 5, bottom_y);

    lv_obj_set_size(p->bottom, s_pipe_w, bottom_body_h);
    lv_obj_set_pos(p->bottom, (lv_coord_t)p->x, bottom_y + PIPE_CAP_H);
}

static void reset_game(void)
{
    s_state = ST_READY;
    s_score = 0;
    update_score();

    s_bird_y = s_ready_y;
    s_bird_vy = 0;
    lv_obj_set_pos(s_bird, s_bird_x, (lv_coord_t)s_bird_y);

    for (int i = 0; i < PIPE_NUM; i++)
    {
        s_pipes[i].x = s_w + 120 + i * s_spacing;
        s_pipes[i].gap_y = random_gap();
        s_pipes[i].scored = false;
        update_pipe(&s_pipes[i]);
    }

    lv_obj_add_flag(s_over_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(s_hint_box, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_tap_layer);

    ESP_LOGI(TAG, "新游戏就绪");
}

static void start_play(void)
{
    s_state = ST_PLAY;
    lv_obj_add_flag(s_hint_box, LV_OBJ_FLAG_HIDDEN);
    s_bird_vy = FLAP_VY * 0.8f;
    ESP_LOGI(TAG, "开始游戏");
}

static void game_over(void)
{
    s_state = ST_OVER;
    s_over_tick = lv_tick_get();

    if (s_score > s_best)
    {
        s_best = s_score;
    }

    lv_label_set_text_fmt(s_over_score, "SCORE %d    BEST %d", s_score, s_best);
    lv_obj_clear_flag(s_over_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_over_panel);
    lv_obj_move_foreground(s_tap_layer);

    ESP_LOGI(TAG, "游戏结束, 得分=%d, 最高=%d", s_score, s_best);
}

/* 点击: 按下立即响应, 用时间戳防抖 */
static void tap_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_PRESSED)
    {
        return;
    }

    uint32_t now = lv_tick_get();
    if (now - s_last_tap < TAP_GUARD_MS)
    {
        return;
    }
    s_last_tap = now;

    if (s_state == ST_READY)
    {
        start_play();
    }
    else if (s_state == ST_PLAY)
    {
        s_bird_vy = FLAP_VY;
    }
    else
    {
        if (now - s_over_tick < OVER_GUARD_MS)
        {
            return;
        }
        reset_game();
        start_play();
    }
}

static void game_tick_cb(lv_timer_t *timer)
{
    uint32_t now = lv_tick_get();

    if (s_state == ST_READY)
    {
        s_bird_y = s_ready_y + sinf(now / 260.0f) * 6.0f;
        lv_obj_set_pos(s_bird, s_bird_x, (lv_coord_t)s_bird_y);
        return;
    }

    if (s_state != ST_PLAY)
    {
        return;
    }

    s_bird_vy += GRAVITY;
    if (s_bird_vy > MAX_VY)
    {
        s_bird_vy = MAX_VY;
    }
    s_bird_y += s_bird_vy;

    if (s_bird_y < 0)
    {
        s_bird_y = 0;
        s_bird_vy = 0;
    }

    if (s_bird_y + BIRD_H >= s_ground_y)
    {
        s_bird_y = s_ground_y - BIRD_H;
        lv_obj_set_pos(s_bird, s_bird_x, (lv_coord_t)s_bird_y);
        game_over();
        return;
    }

    lv_obj_set_pos(s_bird, s_bird_x, (lv_coord_t)s_bird_y);

    int bird_l = s_bird_x + 4;
    int bird_r = s_bird_x + BIRD_W - 4;
    int bird_t = (int)s_bird_y + 4;
    int bird_b = (int)s_bird_y + BIRD_H - 4;

    for (int i = 0; i < PIPE_NUM; i++)
    {
        pipe_t *p = &s_pipes[i];

        p->x -= s_pipe_speed;

        if (p->x < -s_pipe_w - 20)
        {
            p->x += s_spacing * PIPE_NUM;
            p->gap_y = random_gap();
            p->scored = false;
        }

        update_pipe(p);

        if (!p->scored && p->x + s_pipe_w < s_bird_x)
        {
            p->scored = true;
            s_score++;
            update_score();
        }

        int px1 = (int)p->x;
        int px2 = px1 + s_pipe_w;

        if (bird_r > px1 && bird_l < px2)
        {
            if (bird_t < p->gap_y || bird_b > p->gap_y + s_pipe_gap)
            {
                game_over();
                return;
            }
        }
    }
}

static void style_pipe(lv_obj_t *obj)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x5cb85c), 0);
    lv_obj_set_style_bg_grad_color(obj, lv_color_hex(0x479c47), 0);
    lv_obj_set_style_bg_grad_dir(obj, LV_GRAD_DIR_HOR, 0);
    lv_obj_set_style_border_width(obj, 2, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(0x3f8f3f), 0);
    lv_obj_set_style_radius(obj, 5, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
}

static void build_cloud(lv_obj_t *scr, lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *cloud = lv_obj_create(scr);
    lv_obj_set_size(cloud, 100, 28);
    lv_obj_set_pos(cloud, x, y);
    lv_obj_set_style_bg_color(cloud, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_bg_opa(cloud, LV_OPA_70, 0);
    lv_obj_set_style_border_width(cloud, 0, 0);
    lv_obj_set_style_radius(cloud, 14, 0);
    lv_obj_clear_flag(cloud, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(cloud, LV_OBJ_FLAG_CLICKABLE);
}

static void build_bird(lv_obj_t *scr)
{
    s_bird = lv_obj_create(scr);
    lv_obj_set_size(s_bird, BIRD_W, BIRD_H);
    lv_obj_set_pos(s_bird, s_bird_x, s_ready_y);
    lv_obj_set_style_bg_color(s_bird, lv_color_hex(0xf7d51d), 0);
    lv_obj_set_style_border_width(s_bird, 2, 0);
    lv_obj_set_style_border_color(s_bird, lv_color_hex(0xd4a017), 0);
    lv_obj_set_style_radius(s_bird, BIRD_H / 2, 0);
    lv_obj_set_style_pad_all(s_bird, 0, 0);
    lv_obj_clear_flag(s_bird, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(s_bird, LV_OBJ_FLAG_CLICKABLE);

    /* 眼睛 */
    lv_obj_t *eye = lv_obj_create(s_bird);
    lv_obj_set_size(eye, 12, 12);
    lv_obj_set_pos(eye, BIRD_W - 18, 5);
    lv_obj_set_style_bg_color(eye, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_border_width(eye, 1, 0);
    lv_obj_set_style_border_color(eye, lv_color_hex(0x888888), 0);
    lv_obj_set_style_radius(eye, 6, 0);
    lv_obj_set_style_pad_all(eye, 0, 0);
    lv_obj_clear_flag(eye, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(eye, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *pupil = lv_obj_create(eye);
    lv_obj_set_size(pupil, 6, 6);
    lv_obj_set_style_bg_color(pupil, lv_color_hex(0x222222), 0);
    lv_obj_set_style_border_width(pupil, 0, 0);
    lv_obj_set_style_radius(pupil, 3, 0);
    lv_obj_set_style_pad_all(pupil, 0, 0);
    lv_obj_align(pupil, LV_ALIGN_CENTER, 1, 0);
    lv_obj_clear_flag(pupil, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(pupil, LV_OBJ_FLAG_CLICKABLE);

    /* 嘴 */
    lv_obj_t *beak = lv_obj_create(s_bird);
    lv_obj_set_size(beak, 13, 9);
    lv_obj_set_pos(beak, BIRD_W - 3, BIRD_H / 2 - 3);
    lv_obj_set_style_bg_color(beak, lv_color_hex(0xf4a259), 0);
    lv_obj_set_style_border_width(beak, 0, 0);
    lv_obj_set_style_radius(beak, 3, 0);
    lv_obj_set_style_pad_all(beak, 0, 0);
    lv_obj_clear_flag(beak, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(beak, LV_OBJ_FLAG_CLICKABLE);

    /* 翅膀 */
    lv_obj_t *wing = lv_obj_create(s_bird);
    lv_obj_set_size(wing, 15, 9);
    lv_obj_set_pos(wing, 3, BIRD_H - 16);
    lv_obj_set_style_bg_color(wing, lv_color_hex(0xfff3b0), 0);
    lv_obj_set_style_border_width(wing, 0, 0);
    lv_obj_set_style_radius(wing, 4, 0);
    lv_obj_set_style_pad_all(wing, 0, 0);
    lv_obj_clear_flag(wing, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(wing, LV_OBJ_FLAG_CLICKABLE);
}

static void build_ui(void)
{
    lv_obj_t *scr = lv_scr_act();

    s_w = lv_disp_get_hor_res(NULL);
    s_h = lv_disp_get_ver_res(NULL);
    s_ground_y = s_h - GROUND_H;
    s_bird_x = s_w / 5;
    s_pipe_w = (s_w >= 700) ? 80 : 56;
    s_pipe_gap = (s_ground_y >= 360) ? 165 : (s_ground_y * 55 / 100);
    s_spacing = (s_w >= 700) ? 280 : 200;
    s_pipe_speed = (s_w >= 700) ? 3.6f : 2.2f;
    s_ready_y = (s_ground_y - BIRD_H) / 2 - 20;

    lv_obj_set_style_bg_color(scr, lv_color_hex(0x70c5ce), 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* 云朵 */
    build_cloud(scr, 80, 60);
    build_cloud(scr, 330, 110);
    build_cloud(scr, 590, 45);

    /* 地面和草地 */
    lv_obj_t *ground = lv_obj_create(scr);
    lv_obj_set_size(ground, s_w, GROUND_H);
    lv_obj_set_pos(ground, 0, s_ground_y);
    lv_obj_set_style_bg_color(ground, lv_color_hex(0xded895), 0);
    lv_obj_set_style_border_width(ground, 0, 0);
    lv_obj_set_style_radius(ground, 0, 0);
    lv_obj_set_style_pad_all(ground, 0, 0);
    lv_obj_clear_flag(ground, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(ground, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *grass = lv_obj_create(scr);
    lv_obj_set_size(grass, s_w, 12);
    lv_obj_set_pos(grass, 0, s_ground_y);
    lv_obj_set_style_bg_color(grass, lv_color_hex(0x7ec850), 0);
    lv_obj_set_style_border_width(grass, 0, 0);
    lv_obj_set_style_radius(grass, 0, 0);
    lv_obj_set_style_pad_all(grass, 0, 0);
    lv_obj_clear_flag(grass, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(grass, LV_OBJ_FLAG_CLICKABLE);

    /* 管道 */
    for (int i = 0; i < PIPE_NUM; i++)
    {
        pipe_t *p = &s_pipes[i];

        p->top = lv_obj_create(scr);
        style_pipe(p->top);
        p->bottom = lv_obj_create(scr);
        style_pipe(p->bottom);
        p->top_cap = lv_obj_create(scr);
        style_pipe(p->top_cap);
        p->bottom_cap = lv_obj_create(scr);
        style_pipe(p->bottom_cap);
    }

    build_bird(scr);

    /* 分数牌 */
    lv_obj_t *score_box = lv_obj_create(scr);
    lv_obj_set_size(score_box, 120, 54);
    lv_obj_align(score_box, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_set_style_bg_color(score_box, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(score_box, LV_OPA_30, 0);
    lv_obj_set_style_border_width(score_box, 0, 0);
    lv_obj_set_style_radius(score_box, 12, 0);
    lv_obj_set_style_pad_all(score_box, 0, 0);
    lv_obj_clear_flag(score_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(score_box, LV_OBJ_FLAG_CLICKABLE);

    s_score_label = lv_label_create(score_box);
    lv_label_set_text(s_score_label, "0");
    lv_obj_set_style_text_font(s_score_label, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_score_label, lv_color_hex(0xffffff), 0);
    lv_obj_center(s_score_label);

    /* 开始提示 */
    s_hint_box = lv_obj_create(scr);
    lv_obj_set_size(s_hint_box, 220, 44);
    lv_obj_set_pos(s_hint_box, (s_w - 220) / 2, s_ground_y - 100);
    lv_obj_set_style_bg_color(s_hint_box, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(s_hint_box, LV_OPA_30, 0);
    lv_obj_set_style_border_width(s_hint_box, 0, 0);
    lv_obj_set_style_radius(s_hint_box, 22, 0);
    lv_obj_set_style_pad_all(s_hint_box, 0, 0);
    lv_obj_clear_flag(s_hint_box, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(s_hint_box, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *hint_label = lv_label_create(s_hint_box);
    lv_label_set_text(hint_label, "TAP TO FLAP");
    lv_obj_set_style_text_font(hint_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(hint_label, lv_color_hex(0xffffff), 0);
    lv_obj_center(hint_label);

    /* 结束面板 */
    s_over_panel = lv_obj_create(scr);
    lv_obj_set_size(s_over_panel, 360, 220);
    lv_obj_align(s_over_panel, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(s_over_panel, lv_color_hex(0xfff8e7), 0);
    lv_obj_set_style_border_width(s_over_panel, 3, 0);
    lv_obj_set_style_border_color(s_over_panel, lv_color_hex(0x8f7a66), 0);
    lv_obj_set_style_radius(s_over_panel, 14, 0);
    lv_obj_set_style_pad_all(s_over_panel, 0, 0);
    lv_obj_clear_flag(s_over_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(s_over_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(s_over_panel, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *over_title = lv_label_create(s_over_panel);
    lv_label_set_text(over_title, "GAME OVER");
    lv_obj_set_style_text_font(over_title, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(over_title, lv_color_hex(0x776e65), 0);
    lv_obj_align(over_title, LV_ALIGN_TOP_MID, 0, 20);

    s_over_score = lv_label_create(s_over_panel);
    lv_label_set_text(s_over_score, "SCORE 0    BEST 0");
    lv_obj_set_style_text_font(s_over_score, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_over_score, lv_color_hex(0x5a4a3a), 0);
    lv_obj_align(s_over_score, LV_ALIGN_CENTER, 0, 16);

    lv_obj_t *over_hint = lv_label_create(s_over_panel);
    lv_label_set_text(over_hint, "TAP TO RESTART");
    lv_obj_set_style_text_font(over_hint, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(over_hint, lv_color_hex(0x9a8f80), 0);
    lv_obj_align(over_hint, LV_ALIGN_BOTTOM_MID, 0, -20);

    /* 触摸层放在最上面, 全屏透明, 保证任意位置点击都能触发 */
    s_tap_layer = lv_obj_create(scr);
    lv_obj_set_size(s_tap_layer, s_w, s_h);
    lv_obj_set_pos(s_tap_layer, 0, 0);
    lv_obj_set_style_bg_opa(s_tap_layer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_tap_layer, 0, 0);
    lv_obj_set_style_outline_width(s_tap_layer, 0, 0);
    lv_obj_set_style_shadow_width(s_tap_layer, 0, 0);
    lv_obj_set_style_radius(s_tap_layer, 0, 0);
    lv_obj_set_style_pad_all(s_tap_layer, 0, 0);
    lv_obj_clear_flag(s_tap_layer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_tap_layer, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s_tap_layer, tap_cb, LV_EVENT_ALL, NULL);
}

void flappy_bird_start(void)
{
    build_ui();
    reset_game();
    lv_timer_create(game_tick_cb, TICK_MS, NULL);
    ESP_LOGI(TAG, "Flappy Bird 已启动, 点击屏幕开始");
}
