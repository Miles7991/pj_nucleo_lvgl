#include "app_game_2048.h"
#include "app_config.h"

#if (APP_ACTIVE_MODE == APP_MODE_MINI_HUB)

#include "app_launcher.h"
#include "app_storage.h"
#include "main.h"
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define GRID_N          4
#define SWIPE_MIN_PX    18

static uint16_t  s_board[GRID_N][GRID_N];
static uint32_t  s_score = 0;
static uint32_t  s_best = 0;
static bool      s_game_over = false;
static bool      s_won_notified = false;
static lv_point_t s_press_pt;
static bool       s_pressing = false;

static lv_obj_t *s_tile_obj[GRID_N][GRID_N];
static lv_obj_t *s_tile_lbl[GRID_N][GRID_N];
static lv_obj_t *s_score_lbl = NULL;
static lv_obj_t *s_best_lbl = NULL;
static lv_obj_t *s_overlay = NULL;
static lv_obj_t *s_overlay_title = NULL;
static lv_obj_t *s_overlay_sub = NULL;

static uint32_t s_rng = 0x20481337U;
static uint32_t rng_next(void)
{
    s_rng ^= HAL_GetTick();
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static uint32_t tile_bg_hex(uint16_t val)
{
    switch (val) {
        case 0:    return 0x1E293B;
        case 2:    return 0xEEE4DA;
        case 4:    return 0xEDE0C8;
        case 8:    return 0xF2B179;
        case 16:   return 0xF59563;
        case 32:   return 0xF67C5F;
        case 64:   return 0xF65E3B;
        case 128:  return 0xEDCF72;
        case 256:  return 0xEDCC61;
        case 512:  return 0xEDC850;
        case 1024: return 0xEDC53F;
        case 2048: return 0xEDC22E;
        default:   return 0x3C3A32;
    }
}

static uint32_t tile_fg_hex(uint16_t val)
{
    return (val <= 4U) ? 0x334155U : 0xFFFFFFU;
}

static void refresh_ui(void)
{
    for (int r = 0; r < GRID_N; r++) {
        for (int c = 0; c < GRID_N; c++) {
            uint16_t v = s_board[r][c];
            lv_obj_set_style_bg_color(s_tile_obj[r][c], lv_color_hex(tile_bg_hex(v)), 0);
            if (v == 0U) {
                lv_label_set_text(s_tile_lbl[r][c], "");
            } else {
                lv_obj_set_style_text_color(s_tile_lbl[r][c], lv_color_hex(tile_fg_hex(v)), 0);
                lv_obj_set_style_text_font(s_tile_lbl[r][c],
                                           (v >= 1000U) ? &lv_font_montserrat_14 : &lv_font_montserrat_20, 0);
                lv_label_set_text_fmt(s_tile_lbl[r][c], "%u", v);
            }
        }
    }

    if (s_score_lbl != NULL) {
        lv_label_set_text_fmt(s_score_lbl, "%lu", (unsigned long)s_score);
    }
    if (s_best_lbl != NULL) {
        lv_label_set_text_fmt(s_best_lbl, "%lu", (unsigned long)s_best);
    }
}

static void spawn_tile(void)
{
    int empty_r[16], empty_c[16];
    int count = 0;

    for (int r = 0; r < GRID_N; r++) {
        for (int c = 0; c < GRID_N; c++) {
            if (s_board[r][c] == 0U) {
                empty_r[count] = r;
                empty_c[count] = c;
                count++;
            }
        }
    }

    if (count > 0) {
        int idx = (int)(rng_next() % (uint32_t)count);
        s_board[empty_r[idx]][empty_c[idx]] = ((rng_next() % 10U) == 0U) ? 4U : 2U;
    }
}

static bool has_valid_moves(void)
{
    for (int r = 0; r < GRID_N; r++) {
        for (int c = 0; c < GRID_N; c++) {
            if (s_board[r][c] == 0U) return true;
            if (r + 1 < GRID_N && s_board[r][c] == s_board[r + 1][c]) return true;
            if (c + 1 < GRID_N && s_board[r][c] == s_board[r][c + 1]) return true;
        }
    }
    return false;
}

static bool slide_line(uint16_t line[GRID_N])
{
    uint16_t tmp[GRID_N] = {0};
    int pos = 0;
    bool changed = false;

    for (int i = 0; i < GRID_N; i++) {
        if (line[i] != 0U) {
            tmp[pos++] = line[i];
        }
    }

    for (int i = 0; i < GRID_N - 1; i++) {
        if (tmp[i] != 0U && tmp[i] == tmp[i + 1]) {
            tmp[i] = (uint16_t)(tmp[i] * 2U);
            s_score += tmp[i];
            if (tmp[i] == 2048U && !s_won_notified) {
                s_won_notified = true;
            }
            for (int j = i + 1; j < GRID_N - 1; j++) {
                tmp[j] = tmp[j + 1];
            }
            tmp[GRID_N - 1] = 0U;
        }
    }

    for (int i = 0; i < GRID_N; i++) {
        if (line[i] != tmp[i]) {
            changed = true;
            line[i] = tmp[i];
        }
    }
    return changed;
}

/* dir: 0=Left, 1=Right, 2=Up, 3=Down */
static void move_board(int dir)
{
    if (s_game_over) {
        return;
    }

    bool moved = false;
    uint16_t line[GRID_N];

    for (int i = 0; i < GRID_N; i++) {
        for (int j = 0; j < GRID_N; j++) {
            if (dir == 0)      line[j] = s_board[i][j];
            else if (dir == 1) line[j] = s_board[i][GRID_N - 1 - j];
            else if (dir == 2) line[j] = s_board[j][i];
            else               line[j] = s_board[GRID_N - 1 - j][i];
        }

        if (slide_line(line)) {
            moved = true;
            for (int j = 0; j < GRID_N; j++) {
                if (dir == 0)      s_board[i][j] = line[j];
                else if (dir == 1) s_board[i][GRID_N - 1 - j] = line[j];
                else if (dir == 2) s_board[j][i] = line[j];
                else               s_board[GRID_N - 1 - j][i] = line[j];
            }
        }
    }

    if (moved) {
        spawn_tile();
        if (s_score > s_best) {
            s_best = s_score;
            app_storage_update_2048(s_best);
        }
        refresh_ui();

        if (!has_valid_moves()) {
            s_game_over = true;
            if (s_overlay != NULL) {
                lv_label_set_text(s_overlay_title, s_won_notified ? "YOU REACHED 2048!" : "GAME OVER");
                lv_label_set_text_fmt(s_overlay_sub, "Score: %lu", (unsigned long)s_score);
                lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void reset_game(void)
{
    memset(s_board, 0, sizeof(s_board));
    s_score = 0;
    s_game_over = false;
    s_won_notified = false;

    app_highscores_t sc;
    app_storage_get_scores(&sc);
    s_best = sc.best_2048;

    spawn_tile();
    spawn_tile();
    if (s_overlay != NULL) {
        lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    }
    refresh_ui();
}

static void back_btn_cb(lv_event_t *e)
{
    (void)e;
    app_launcher_show_home();
}

static void reset_btn_cb(lv_event_t *e)
{
    (void)e;
    reset_game();
}

static void board_touch_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL) {
        return;
    }

    if (code == LV_EVENT_PRESSED) {
        lv_indev_get_point(indev, &s_press_pt);
        s_pressing = true;
    } else if (code == LV_EVENT_RELEASED && s_pressing) {
        s_pressing = false;
        lv_point_t rel;
        lv_indev_get_point(indev, &rel);

        int32_t dx = rel.x - s_press_pt.x;
        int32_t dy = rel.y - s_press_pt.y;
        int32_t adx = (dx >= 0) ? dx : -dx;
        int32_t ady = (dy >= 0) ? dy : -dy;

        if (adx >= SWIPE_MIN_PX || ady >= SWIPE_MIN_PX) {
            if (adx > ady) {
                move_board((dx < 0) ? 0 : 1);
            } else {
                move_board((dy < 0) ? 2 : 3);
            }
        }
    }
}

void app_game_2048_open(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0F172A), 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Top Header */
    lv_obj_t *hdr = lv_obj_create(scr);
    lv_obj_set_pos(hdr, 0, 0);
    lv_obj_set_size(hdr, 240, 34);
    lv_obj_set_style_bg_color(hdr, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_radius(hdr, 0, 0);
    lv_obj_set_style_pad_hor(hdr, 6, 0);
    lv_obj_remove_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *back = lv_button_create(hdr);
    lv_obj_set_size(back, 56, 24);
    lv_obj_align(back, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x334155), 0);
    lv_obj_set_style_radius(back, 6, 0);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_add_event_cb(back, back_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bl = lv_label_create(back);
    lv_label_set_text(bl, "< Home");
    lv_obj_set_style_text_font(bl, &lv_font_montserrat_12, 0);
    lv_obj_center(bl);

    lv_obj_t *ttl = lv_label_create(hdr);
    lv_label_set_text(ttl, "2048");
    lv_obj_set_style_text_font(ttl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(ttl, lv_color_hex(0xF59E0B), 0);
    lv_obj_center(ttl);

    lv_obj_t *rst = lv_button_create(hdr);
    lv_obj_set_size(rst, 48, 24);
    lv_obj_align(rst, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(rst, lv_color_hex(0xD97706), 0);
    lv_obj_set_style_radius(rst, 6, 0);
    lv_obj_set_style_shadow_width(rst, 0, 0);
    lv_obj_add_event_cb(rst, reset_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rl = lv_label_create(rst);
    lv_label_set_text(rl, "New");
    lv_obj_set_style_text_font(rl, &lv_font_montserrat_12, 0);
    lv_obj_center(rl);

    /* Score Boxes */
    lv_obj_t *sc_box = lv_obj_create(scr);
    lv_obj_set_pos(sc_box, 10, 38);
    lv_obj_set_size(sc_box, 106, 30);
    lv_obj_set_style_bg_color(sc_box, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(sc_box, 0, 0);
    lv_obj_set_style_radius(sc_box, 8, 0);
    lv_obj_set_style_pad_hor(sc_box, 8, 0);
    lv_obj_remove_flag(sc_box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *sc_tag = lv_label_create(sc_box);
    lv_label_set_text(sc_tag, "SCORE");
    lv_obj_set_style_text_font(sc_tag, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(sc_tag, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(sc_tag, LV_ALIGN_LEFT_MID, 0, 0);

    s_score_lbl = lv_label_create(sc_box);
    lv_obj_set_style_text_font(s_score_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_score_lbl, lv_color_hex(0xF8FAFC), 0);
    lv_obj_align(s_score_lbl, LV_ALIGN_RIGHT_MID, 0, 0);

    lv_obj_t *bs_box = lv_obj_create(scr);
    lv_obj_set_pos(bs_box, 124, 38);
    lv_obj_set_size(bs_box, 106, 30);
    lv_obj_set_style_bg_color(bs_box, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(bs_box, 0, 0);
    lv_obj_set_style_radius(bs_box, 8, 0);
    lv_obj_set_style_pad_hor(bs_box, 8, 0);
    lv_obj_remove_flag(bs_box, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bs_tag = lv_label_create(bs_box);
    lv_label_set_text(bs_tag, "BEST");
    lv_obj_set_style_text_font(bs_tag, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(bs_tag, lv_color_hex(0xFBBF24), 0);
    lv_obj_align(bs_tag, LV_ALIGN_LEFT_MID, 0, 0);

    s_best_lbl = lv_label_create(bs_box);
    lv_obj_set_style_text_font(s_best_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_best_lbl, lv_color_hex(0xFDE68A), 0);
    lv_obj_align(s_best_lbl, LV_ALIGN_RIGHT_MID, 0, 0);

    /* 4x4 Board Container (222x222 centered at y=74) */
    lv_obj_t *board = lv_obj_create(scr);
    lv_obj_set_pos(board, 9, 74);
    lv_obj_set_size(board, 222, 222);
    lv_obj_set_style_bg_color(board, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(board, 0, 0);
    lv_obj_set_style_radius(board, 10, 0);
    lv_obj_set_style_pad_all(board, 0, 0);
    lv_obj_remove_flag(board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(board, board_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(board, board_touch_cb, LV_EVENT_RELEASED, NULL);

    for (int r = 0; r < GRID_N; r++) {
        for (int c = 0; c < GRID_N; c++) {
            lv_obj_t *tile = lv_obj_create(board);
            lv_obj_set_pos(tile, 6 + c * 54, 6 + r * 54);
            lv_obj_set_size(tile, 48, 48);
            lv_obj_set_style_border_width(tile, 0, 0);
            lv_obj_set_style_radius(tile, 8, 0);
            lv_obj_set_style_pad_all(tile, 0, 0);
            lv_obj_remove_flag(tile, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t *lbl = lv_label_create(tile);
            lv_obj_center(lbl);

            s_tile_obj[r][c] = tile;
            s_tile_lbl[r][c] = lbl;
        }
    }

    /* Hint footer */
    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "Swipe on board to merge tiles");
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x64748B), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -4);

    /* Game Over Overlay */
    s_overlay = lv_obj_create(board);
    lv_obj_set_size(s_overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(s_overlay, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_overlay, 0, 0);
    lv_obj_set_style_radius(s_overlay, 10, 0);
    lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);

    s_overlay_title = lv_label_create(s_overlay);
    lv_obj_set_style_text_font(s_overlay_title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_overlay_title, lv_color_hex(0xF8FAFC), 0);
    lv_obj_align(s_overlay_title, LV_ALIGN_CENTER, 0, -28);

    s_overlay_sub = lv_label_create(s_overlay);
    lv_obj_set_style_text_font(s_overlay_sub, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_overlay_sub, lv_color_hex(0xFBBF24), 0);
    lv_obj_align(s_overlay_sub, LV_ALIGN_CENTER, 0, 2);

    lv_obj_t *again = lv_button_create(s_overlay);
    lv_obj_set_size(again, 110, 34);
    lv_obj_align(again, LV_ALIGN_CENTER, 0, 42);
    lv_obj_set_style_bg_color(again, lv_color_hex(0xF59E0B), 0);
    lv_obj_set_style_radius(again, 8, 0);
    lv_obj_add_event_cb(again, reset_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *al = lv_label_create(again);
    lv_label_set_text(al, "Play Again");
    lv_obj_set_style_text_color(al, lv_color_hex(0x0F172A), 0);
    lv_obj_center(al);

    reset_game();
}

void app_game_2048_close(void)
{
    s_score_lbl = NULL;
    s_best_lbl = NULL;
    s_overlay = NULL;
    s_overlay_title = NULL;
    s_overlay_sub = NULL;
    s_pressing = false;
}

#else

void app_game_2048_open(void) {}
void app_game_2048_close(void) {}

#endif
