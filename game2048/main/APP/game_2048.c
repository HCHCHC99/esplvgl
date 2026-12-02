/**
 ****************************************************************************************************
 * @file        game_2048.c
 * @brief       2048 触摸版小游戏 (LVGL 8.4)
 * @note        手指在屏幕上滑动来移动方块, 相同数字合并, 目标 2048
 ****************************************************************************************************
 */

#include "game_2048.h"
#include "lvgl.h"
#include "esp_random.h"
#include "esp_log.h"
#include <string.h>

#define N       4
#define TAG     "GAME2048"

static lv_obj_t *s_tiles[N][N];
static lv_obj_t *s_tile_labels[N][N];
static lv_obj_t *s_score_value;
static lv_obj_t *s_overlay;
static lv_obj_t *s_overlay_title;
static lv_obj_t *s_overlay_btn_label;

static int s_board[N][N];
static uint32_t s_score;
static bool s_game_over;
static bool s_win_shown;
static bool s_win_pending;
static lv_coord_t s_gap;

static void reset_game(void);
static void update_ui(void);

/* 不同数字对应的方块颜色 */
static lv_color_t tile_color(int v)
{
    switch (v)
    {
    case 2:    return lv_color_hex(0xeee4da);
    case 4:    return lv_color_hex(0xede0c8);
    case 8:    return lv_color_hex(0xf2b179);
    case 16:   return lv_color_hex(0xf59563);
    case 32:   return lv_color_hex(0xf67c5f);
    case 64:   return lv_color_hex(0xf65e3b);
    case 128:  return lv_color_hex(0xedcf72);
    case 256:  return lv_color_hex(0xedcc61);
    case 512:  return lv_color_hex(0xedc850);
    case 1024: return lv_color_hex(0xedc53f);
    case 2048: return lv_color_hex(0xedc22e);
    default:   return lv_color_hex(0x3c3a32);
    }
}

static void update_score(void)
{
    lv_label_set_text_fmt(s_score_value, "%lu", (unsigned long)s_score);
}

static void update_ui(void)
{
    for (int r = 0; r < N; r++)
    {
        for (int c = 0; c < N; c++)
        {
            int v = s_board[r][c];
            lv_obj_t *tile = s_tiles[r][c];
            lv_obj_t *label = s_tile_labels[r][c];

            if (v == 0)
            {
                lv_obj_add_flag(tile, LV_OBJ_FLAG_HIDDEN);
                continue;
            }

            lv_obj_clear_flag(tile, LV_OBJ_FLAG_HIDDEN);
            lv_obj_set_style_bg_color(tile, tile_color(v), 0);
            lv_label_set_text_fmt(label, "%d", v);
            lv_obj_set_style_text_color(label,
                                        v <= 4 ? lv_color_hex(0x776e65) : lv_color_hex(0xf9f6f2), 0);
        }
    }
}

/* 在随机空位生成 2 或 4 */
static void spawn_tile(void)
{
    int empty[N * N];
    int count = 0;

    for (int r = 0; r < N; r++)
    {
        for (int c = 0; c < N; c++)
        {
            if (s_board[r][c] == 0)
            {
                empty[count++] = r * N + c;
            }
        }
    }

    if (count == 0)
    {
        return;
    }

    int idx = empty[esp_random() % count];
    s_board[idx / N][idx % N] = (esp_random() % 10 == 0) ? 4 : 2;
}

/* 是否已无路可走 */
static bool is_game_over(void)
{
    for (int r = 0; r < N; r++)
    {
        for (int c = 0; c < N; c++)
        {
            if (s_board[r][c] == 0)
            {
                return false;
            }
            if (r + 1 < N && s_board[r][c] == s_board[r + 1][c])
            {
                return false;
            }
            if (c + 1 < N && s_board[r][c] == s_board[r][c + 1])
            {
                return false;
            }
        }
    }
    return true;
}

/* 把一行数字向数组下标 0 方向滑动合并 */
static bool slide_array(int *v, uint32_t *gain)
{
    int out[N] = {0};
    int n = 0;

    for (int i = 0; i < N; i++)
    {
        if (v[i] != 0)
        {
            out[n++] = v[i];
        }
    }

    for (int i = 0; i < n - 1; i++)
    {
        if (out[i] == out[i + 1])
        {
            out[i] *= 2;
            *gain += out[i];
            if (out[i] == 2048)
            {
                s_win_pending = true;
            }
            for (int j = i + 1; j < n - 1; j++)
            {
                out[j] = out[j + 1];
            }
            out[--n] = 0;
        }
    }

    bool changed = false;
    for (int i = 0; i < N; i++)
    {
        if (v[i] != out[i])
        {
            changed = true;
        }
        v[i] = out[i];
    }
    return changed;
}

/* 按方向取一行/一列的坐标: 0上 1下 2左 3右 */
static void line_pos(int dir, int line, int i, int *r, int *c)
{
    switch (dir)
    {
    case 0: *r = i;         *c = line;     break;   /* 上: 从上往下取 */
    case 1: *r = N - 1 - i; *c = line;     break;   /* 下: 从下往上取 */
    case 2: *r = line;      *c = i;        break;   /* 左: 从左往右取 */
    default:*r = line;      *c = N - 1 - i;break;   /* 右: 从右往左取 */
    }
}

static void do_move(int dir)
{
    if (s_game_over)
    {
        return;
    }

    int before[N][N];
    memcpy(before, s_board, sizeof(before));

    uint32_t gain = 0;
    for (int line = 0; line < N; line++)
    {
        int cells[N];
        for (int i = 0; i < N; i++)
        {
            int r, c;
            line_pos(dir, line, i, &r, &c);
            cells[i] = s_board[r][c];
        }

        slide_array(cells, &gain);

        for (int i = 0; i < N; i++)
        {
            int r, c;
            line_pos(dir, line, i, &r, &c);
            s_board[r][c] = cells[i];
        }
    }

    if (memcmp(before, s_board, sizeof(before)) == 0)
    {
        return;
    }

    s_score += gain;
    spawn_tile();
    update_ui();
    update_score();

    ESP_LOGI(TAG, "方向=%d 得分=%lu", dir, (unsigned long)s_score);

    if (s_win_pending && !s_win_shown)
    {
        s_win_shown = true;
        lv_label_set_text(s_overlay_title, "YOU WIN!");
        lv_label_set_text(s_overlay_btn_label, "KEEP GOING");
        lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s_overlay);
    }
    else if (is_game_over())
    {
        s_game_over = true;
        lv_label_set_text(s_overlay_title, "GAME OVER");
        lv_label_set_text(s_overlay_btn_label, "RESTART");
        lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(s_overlay);
    }
}

/* 触摸滑动识别 */
static void screen_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    static lv_point_t start;

    if (code == LV_EVENT_PRESSED)
    {
        lv_indev_t *indev = lv_indev_get_act();
        if (indev)
        {
            lv_indev_get_point(indev, &start);
        }
    }
    else if (code == LV_EVENT_RELEASED)
    {
        if (!lv_obj_has_flag(s_overlay, LV_OBJ_FLAG_HIDDEN))
        {
            return;
        }

        lv_indev_t *indev = lv_indev_get_act();
        if (indev == NULL)
        {
            return;
        }

        lv_point_t now;
        lv_indev_get_point(indev, &now);
        int dx = now.x - start.x;
        int dy = now.y - start.y;
        int adx = dx < 0 ? -dx : dx;
        int ady = dy < 0 ? -dy : dy;

        if (adx < 60 && ady < 60)
        {
            return;     /* 当作点击, 不移动 */
        }

        if (adx > ady)
        {
            do_move(dx > 0 ? 3 : 2);
        }
        else
        {
            do_move(dy > 0 ? 1 : 0);
        }
    }
}

static void overlay_btn_cb(lv_event_t *e)
{
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    if (s_game_over)
    {
        reset_game();
    }
}

static void restart_btn_cb(lv_event_t *e)
{
    reset_game();
}

static void reset_game(void)
{
    memset(s_board, 0, sizeof(s_board));
    s_score = 0;
    s_game_over = false;
    s_win_shown = false;
    s_win_pending = false;

    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);

    spawn_tile();
    spawn_tile();
    update_ui();
    update_score();

    ESP_LOGI(TAG, "新游戏开始");
}

static void build_ui(void)
{
    lv_obj_t *scr = lv_scr_act();
    lv_coord_t w = lv_disp_get_hor_res(NULL);
    lv_coord_t h = lv_disp_get_ver_res(NULL);

    lv_obj_set_style_bg_color(scr, lv_color_hex(0xfaf8ef), 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);

    s_gap = 10;

    /* 棋盘尺寸: 高度留边, 同时保证右侧信息栏有空间 */
    lv_coord_t board_size = h - 40;
    lv_coord_t max_board = (lv_coord_t)(w * 55 / 100);
    if (board_size > max_board)
    {
        board_size = max_board;
    }

    lv_coord_t cell = (board_size - s_gap * (N + 1)) / N;
    board_size = cell * N + s_gap * (N + 1);

    lv_coord_t bx = 20;
    lv_coord_t by = (h - board_size) / 2;

    /* 棋盘底板 */
    lv_obj_t *board = lv_obj_create(scr);
    lv_obj_set_size(board, board_size, board_size);
    lv_obj_set_pos(board, bx, by);
    lv_obj_set_style_bg_color(board, lv_color_hex(0xbbada0), 0);
    lv_obj_set_style_radius(board, 10, 0);
    lv_obj_set_style_border_width(board, 0, 0);
    lv_obj_set_style_pad_all(board, 0, 0);
    lv_obj_clear_flag(board, LV_OBJ_FLAG_SCROLLABLE);

    /* 16 个方块 */
    for (int r = 0; r < N; r++)
    {
        for (int c = 0; c < N; c++)
        {
            lv_obj_t *tile = lv_obj_create(board);
            lv_obj_set_size(tile, cell, cell);
            lv_obj_set_pos(tile, s_gap + c * (cell + s_gap), s_gap + r * (cell + s_gap));
            lv_obj_set_style_radius(tile, 8, 0);
            lv_obj_set_style_border_width(tile, 0, 0);
            lv_obj_set_style_pad_all(tile, 0, 0);
            lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t *label = lv_label_create(tile);
            lv_obj_set_style_text_font(label, &lv_font_montserrat_28, 0);
            lv_label_set_text(label, "");
            lv_obj_center(label);

            s_tiles[r][c] = tile;
            s_tile_labels[r][c] = label;
        }
    }

    /* 右侧信息栏 */
    lv_coord_t px = bx + board_size + 30;
    lv_coord_t pw = w - px - 20;

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "2048");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x776e65), 0);
    lv_obj_set_pos(title, px, by);

    lv_obj_t *score_box = lv_obj_create(scr);
    lv_obj_set_size(score_box, pw, 92);
    lv_obj_set_pos(score_box, px, by + 50);
    lv_obj_set_style_bg_color(score_box, lv_color_hex(0xbbada0), 0);
    lv_obj_set_style_radius(score_box, 8, 0);
    lv_obj_set_style_border_width(score_box, 0, 0);
    lv_obj_set_style_pad_all(score_box, 0, 0);
    lv_obj_clear_flag(score_box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *score_cap = lv_label_create(score_box);
    lv_label_set_text(score_cap, "SCORE");
    lv_obj_set_style_text_font(score_cap, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(score_cap, lv_color_hex(0xeee4da), 0);
    lv_obj_align(score_cap, LV_ALIGN_TOP_MID, 0, 8);

    s_score_value = lv_label_create(score_box);
    lv_label_set_text(s_score_value, "0");
    lv_obj_set_style_text_font(s_score_value, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_score_value, lv_color_hex(0xf9f6f2), 0);
    lv_obj_align(s_score_value, LV_ALIGN_CENTER, 0, 14);

    lv_obj_t *tip = lv_label_create(scr);
    lv_label_set_text(tip, "Swipe to move tiles\n\nJoin the same numbers\nto reach 2048!");
    lv_obj_set_style_text_font(tip, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(tip, lv_color_hex(0x776e65), 0);
    lv_obj_set_width(tip, pw);
    lv_label_set_long_mode(tip, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(tip, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(tip, px, by + 160);

    lv_obj_t *restart = lv_btn_create(scr);
    lv_obj_set_size(restart, pw, 56);
    lv_obj_set_pos(restart, px, h - 80);
    lv_obj_set_style_bg_color(restart, lv_color_hex(0x8f7a66), 0);
    lv_obj_set_style_bg_color(restart, lv_color_hex(0x7a6858), LV_STATE_PRESSED);
    lv_obj_set_style_radius(restart, 8, 0);
    lv_obj_set_style_shadow_width(restart, 0, 0);
    lv_obj_add_event_cb(restart, restart_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *restart_label = lv_label_create(restart);
    lv_label_set_text(restart_label, "RESTART");
    lv_obj_set_style_text_font(restart_label, &lv_font_montserrat_16, 0);
    lv_obj_center(restart_label);

    /* 胜利/失败提示层 */
    s_overlay = lv_obj_create(scr);
    lv_obj_set_size(s_overlay, w, h);
    lv_obj_set_pos(s_overlay, 0, 0);
    lv_obj_set_style_bg_color(s_overlay, lv_color_hex(0xfaf8ef), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_overlay, 0, 0);
    lv_obj_set_style_radius(s_overlay, 0, 0);
    lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);

    s_overlay_title = lv_label_create(s_overlay);
    lv_label_set_text(s_overlay_title, "");
    lv_obj_set_style_text_font(s_overlay_title, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_overlay_title, lv_color_hex(0x776e65), 0);
    lv_obj_align(s_overlay_title, LV_ALIGN_CENTER, 0, -70);

    lv_obj_t *overlay_btn = lv_btn_create(s_overlay);
    lv_obj_set_size(overlay_btn, 220, 60);
    lv_obj_align(overlay_btn, LV_ALIGN_CENTER, 0, 30);
    lv_obj_set_style_bg_color(overlay_btn, lv_color_hex(0x8f7a66), 0);
    lv_obj_set_style_bg_color(overlay_btn, lv_color_hex(0x7a6858), LV_STATE_PRESSED);
    lv_obj_set_style_radius(overlay_btn, 8, 0);
    lv_obj_set_style_shadow_width(overlay_btn, 0, 0);
    lv_obj_add_event_cb(overlay_btn, overlay_btn_cb, LV_EVENT_CLICKED, NULL);

    s_overlay_btn_label = lv_label_create(overlay_btn);
    lv_label_set_text(s_overlay_btn_label, "");
    lv_obj_set_style_text_font(s_overlay_btn_label, &lv_font_montserrat_16, 0);
    lv_obj_center(s_overlay_btn_label);

    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_event_cb(scr, screen_event_cb, LV_EVENT_ALL, NULL);
}

void game_2048_start(void)
{
    build_ui();
    reset_game();
    ESP_LOGI(TAG, "2048 游戏已启动, 手指滑动开始游戏");
}
