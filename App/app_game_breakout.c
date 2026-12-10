#include "app_game_breakout.h"
#include "app_config.h"

#if (APP_ACTIVE_MODE == APP_MODE_MINI_HUB)

#include "app_launcher.h"
#include "app_storage.h"
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

#define FIELD_X          4
#define FIELD_Y          52
#define FIELD_W          232
#define FIELD_H          262

#define BRICK_ROWS       5
#define BRICK_COLS       6
#define BRICK_W          34
#define BRICK_H          14
#define BRICK_GAP_X      3
#define BRICK_GAP_Y      4
#define BRICK_OFF_X      6
#define BRICK_OFF_Y      10

#define PADDLE_W         56
#define PADDLE_H         10
#define PADDLE_Y         (FIELD_H - 22)

#define BALL_SIZE        10
#define FP_SHIFT         4      /* 16 sub-pixels per pixel */
#define FP_ONE           (1 << FP_SHIFT)

static lv_timer_t *s_timer = NULL;
static lv_obj_t   *s_field = NULL;
static lv_obj_t   *s_bricks[BRICK_ROWS][BRICK_COLS];
static bool        s_brick_alive[BRICK_ROWS][BRICK_COLS];
static lv_obj_t   *s_paddle = NULL;
static lv_obj_t   *s_ball = NULL;
static lv_obj_t   *s_hdr_lbl = NULL;
static lv_obj_t   *s_best_lbl = NULL;
static lv_obj_t   *s_lives_lbl = NULL;
static lv_obj_t   *s_pause_lbl = NULL;
static lv_obj_t   *s_hint_lbl = NULL;
static lv_obj_t   *s_overlay = NULL;
static lv_obj_t   *s_overlay_sub = NULL;

static int32_t  s_paddle_x = (FIELD_W - PADDLE_W) / 2;
static int32_t  s_ball_x = 0;   /* Fixed-point << 4 */
static int32_t  s_ball_y = 0;   /* Fixed-point << 4 */
static int32_t  s_ball_vx = 0;
static int32_t  s_ball_vy = 0;
static uint32_t s_score = 0;
static uint32_t s_best = 0;
static uint8_t  s_lives = 3;
static uint8_t  s_level = 1;
static uint8_t  s_bricks_left = 0;
static bool     s_launched = false;
static bool     s_paused = false;
static bool     s_game_over = false;

static const uint32_t s_row_colors[BRICK_ROWS] = {
    0xEF4444, /* Red */
    0xF97316, /* Orange */
    0xF59E0B, /* Amber */
    0x10B981, /* Emerald */
    0x06B6D4, /* Cyan */
};

static void update_hud(void)
{
    if (s_hdr_lbl != NULL) {
        lv_label_set_text_fmt(s_hdr_lbl, "SC:%lu  L%u", (unsigned long)s_score, s_level);
    }
    if (s_best_lbl != NULL) {
        lv_label_set_text_fmt(s_best_lbl, "BEST: %lu", (unsigned long)s_best);
    }
    if (s_lives_lbl != NULL) {
        const char *hearts = (s_lives >= 3) ? "OOO" : (s_lives == 2) ? "OO" : (s_lives == 1) ? "O" : "-";
        lv_label_set_text_fmt(s_lives_lbl, "LIFE: %s", hearts);
    }
}

static void place_ball_on_paddle(void)
{
    s_launched = false;
    s_ball_x = (s_paddle_x + (PADDLE_W - BALL_SIZE) / 2) << FP_SHIFT;
    s_ball_y = (PADDLE_Y - BALL_SIZE - 2) << FP_SHIFT;
    int32_t spd = 38 + (int32_t)(s_level - 1U) * 6; /* ~2.4 px/tick base */
    if (spd > 68) spd = 68;
    s_ball_vx = spd / 2;
    s_ball_vy = -spd;

    if (s_ball != NULL) {
        lv_obj_set_pos(s_ball, s_ball_x >> FP_SHIFT, s_ball_y >> FP_SHIFT);
    }
    if (s_hint_lbl != NULL) {
        lv_obj_remove_flag(s_hint_lbl, LV_OBJ_FLAG_HIDDEN);
    }
}

static void setup_bricks(void)
{
    s_bricks_left = BRICK_ROWS * BRICK_COLS;
    for (int r = 0; r < BRICK_ROWS; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            s_brick_alive[r][c] = true;
            if (s_bricks[r][c] != NULL) {
                lv_obj_remove_flag(s_bricks[r][c], LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void reset_game(void)
{
    app_highscores_t sc;
    app_storage_get_scores(&sc);
    s_best = sc.best_breakout;

    s_score = 0;
    s_lives = 3;
    s_level = 1;
    s_paused = false;
    s_game_over = false;
    s_paddle_x = (FIELD_W - PADDLE_W) / 2;

    if (s_paddle != NULL) {
        lv_obj_set_pos(s_paddle, s_paddle_x, PADDLE_Y);
    }
    if (s_pause_lbl != NULL) {
        lv_label_set_text(s_pause_lbl, "Pause");
    }
    if (s_overlay != NULL) {
        lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    }

    setup_bricks();
    place_ball_on_paddle();
    update_hud();
}

static void game_tick_cb(lv_timer_t *t)
{
    (void)t;
    if (s_paused || s_game_over || !s_launched) {
        return;
    }

    s_ball_x += s_ball_vx;
    s_ball_y += s_ball_vy;

    int32_t bx = s_ball_x >> FP_SHIFT;
    int32_t by = s_ball_y >> FP_SHIFT;

    /* Wall bounce */
    if (bx <= 0) {
        bx = 0;
        s_ball_x = 0;
        if (s_ball_vx < 0) s_ball_vx = -s_ball_vx;
    } else if (bx >= FIELD_W - BALL_SIZE) {
        bx = FIELD_W - BALL_SIZE;
        s_ball_x = bx << FP_SHIFT;
        if (s_ball_vx > 0) s_ball_vx = -s_ball_vx;
    }

    if (by <= 0) {
        by = 0;
        s_ball_y = 0;
        if (s_ball_vy < 0) s_ball_vy = -s_ball_vy;
    }

    /* Paddle collision */
    if (s_ball_vy > 0 &&
        (by + BALL_SIZE) >= PADDLE_Y &&
        by <= (PADDLE_Y + PADDLE_H) &&
        (bx + BALL_SIZE) >= s_paddle_x &&
        bx <= (s_paddle_x + PADDLE_W)) {
        by = PADDLE_Y - BALL_SIZE;
        s_ball_y = by << FP_SHIFT;
        s_ball_vy = -s_ball_vy;

        /* Angle control based on hit position relative to paddle center */
        int32_t ball_cx = bx + BALL_SIZE / 2;
        int32_t pad_cx = s_paddle_x + PADDLE_W / 2;
        int32_t offset = ball_cx - pad_cx; /* -28 .. +28 */
        s_ball_vx = (offset * 52) / (PADDLE_W / 2);
        if (s_ball_vx > -10 && s_ball_vx < 10) {
            s_ball_vx = (offset >= 0) ? 12 : -12;
        }
    }

    /* Brick collision */
    for (int r = 0; r < BRICK_ROWS; r++) {
        int32_t ry = BRICK_OFF_Y + r * (BRICK_H + BRICK_GAP_Y);
        if (by + BALL_SIZE < ry || by > ry + BRICK_H) {
            continue;
        }
        for (int c = 0; c < BRICK_COLS; c++) {
            if (!s_brick_alive[r][c]) continue;
            int32_t rx = BRICK_OFF_X + c * (BRICK_W + BRICK_GAP_X);
            if (bx + BALL_SIZE >= rx && bx <= rx + BRICK_W) {
                s_brick_alive[r][c] = false;
                lv_obj_add_flag(s_bricks[r][c], LV_OBJ_FLAG_HIDDEN);
                s_bricks_left--;

                /* Reflect along smaller overlap axis */
                int32_t overlap_l = (bx + BALL_SIZE) - rx;
                int32_t overlap_r = (rx + BRICK_W) - bx;
                int32_t overlap_t = (by + BALL_SIZE) - ry;
                int32_t overlap_b = (ry + BRICK_H) - by;
                int32_t min_x = (overlap_l < overlap_r) ? overlap_l : overlap_r;
                int32_t min_y = (overlap_t < overlap_b) ? overlap_t : overlap_b;
                if (min_x < min_y) {
                    s_ball_vx = -s_ball_vx;
                } else {
                    s_ball_vy = -s_ball_vy;
                }

                s_score += (uint32_t)(BRICK_ROWS - r) * 10U;
                if (s_score > s_best) {
                    s_best = s_score;
                    app_storage_update_breakout(s_best);
                }
                update_hud();
                goto brick_done;
            }
        }
    }
brick_done:

    /* Level clear check */
    if (s_bricks_left == 0U) {
        s_level++;
        s_score += 100U;
        if (s_score > s_best) {
            s_best = s_score;
            app_storage_update_breakout(s_best);
        }
        setup_bricks();
        place_ball_on_paddle();
        update_hud();
        return;
    }

    /* Bottom miss check */
    if (by >= FIELD_H) {
        if (s_lives > 1U) {
            s_lives--;
            place_ball_on_paddle();
            update_hud();
        } else {
            s_lives = 0;
            s_game_over = true;
            update_hud();
            if (s_overlay != NULL) {
                lv_label_set_text_fmt(s_overlay_sub, "Score: %lu  Best: %lu",
                                      (unsigned long)s_score, (unsigned long)s_best);
                lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
            }
        }
        return;
    }

    lv_obj_set_pos(s_ball, bx, by);
}

static void field_touch_cb(lv_event_t *e)
{
    if (s_game_over || s_paused) {
        return;
    }

    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL) {
        return;
    }

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    int32_t nx = (pt.x - FIELD_X) - (PADDLE_W / 2);
    if (nx < 0) nx = 0;
    if (nx > FIELD_W - PADDLE_W) nx = FIELD_W - PADDLE_W;

    s_paddle_x = nx;
    lv_obj_set_pos(s_paddle, s_paddle_x, PADDLE_Y);

    if (!s_launched) {
        s_ball_x = (s_paddle_x + (PADDLE_W - BALL_SIZE) / 2) << FP_SHIFT;
        lv_obj_set_pos(s_ball, s_ball_x >> FP_SHIFT, s_ball_y >> FP_SHIFT);
        if (lv_event_get_code(e) == LV_EVENT_RELEASED) {
            s_launched = true;
            if (s_hint_lbl != NULL) {
                lv_obj_add_flag(s_hint_lbl, LV_OBJ_FLAG_HIDDEN);
            }
        }
    }
}

static void back_btn_cb(lv_event_t *e)
{
    (void)e;
    app_launcher_show_home();
}

static void pause_btn_cb(lv_event_t *e)
{
    (void)e;
    if (s_game_over) {
        reset_game();
        return;
    }
    s_paused = !s_paused;
    if (s_pause_lbl != NULL) {
        lv_label_set_text(s_pause_lbl, s_paused ? "Go" : "Pause");
    }
}

static void again_btn_cb(lv_event_t *e)
{
    (void)e;
    reset_game();
}

void app_game_breakout_open(void)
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

    s_hdr_lbl = lv_label_create(hdr);
    lv_obj_set_style_text_font(s_hdr_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_hdr_lbl, lv_color_hex(0x22D3EE), 0);
    lv_obj_center(s_hdr_lbl);

    lv_obj_t *pbtn = lv_button_create(hdr);
    lv_obj_set_size(pbtn, 50, 24);
    lv_obj_align(pbtn, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(pbtn, lv_color_hex(0x0891B2), 0);
    lv_obj_set_style_radius(pbtn, 6, 0);
    lv_obj_set_style_shadow_width(pbtn, 0, 0);
    lv_obj_add_event_cb(pbtn, pause_btn_cb, LV_EVENT_CLICKED, NULL);
    s_pause_lbl = lv_label_create(pbtn);
    lv_label_set_text(s_pause_lbl, "Pause");
    lv_obj_set_style_text_font(s_pause_lbl, &lv_font_montserrat_12, 0);
    lv_obj_center(s_pause_lbl);

    /* Sub-status strip */
    s_best_lbl = lv_label_create(scr);
    lv_obj_set_pos(s_best_lbl, 8, 36);
    lv_obj_set_style_text_font(s_best_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_best_lbl, lv_color_hex(0x94A3B8), 0);

    s_lives_lbl = lv_label_create(scr);
    lv_obj_align(s_lives_lbl, LV_ALIGN_TOP_RIGHT, -8, 36);
    lv_obj_set_style_text_font(s_lives_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_lives_lbl, lv_color_hex(0xF87171), 0);

    /* Playfield */
    s_field = lv_obj_create(scr);
    lv_obj_set_pos(s_field, FIELD_X, FIELD_Y);
    lv_obj_set_size(s_field, FIELD_W, FIELD_H);
    lv_obj_set_style_bg_color(s_field, lv_color_hex(0x020617), 0);
    lv_obj_set_style_border_color(s_field, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(s_field, 1, 0);
    lv_obj_set_style_radius(s_field, 6, 0);
    lv_obj_set_style_pad_all(s_field, 0, 0);
    lv_obj_remove_flag(s_field, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_field, field_touch_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(s_field, field_touch_cb, LV_EVENT_RELEASED, NULL);

    /* Bricks */
    for (int r = 0; r < BRICK_ROWS; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            lv_obj_t *b = lv_obj_create(s_field);
            lv_obj_set_pos(b, BRICK_OFF_X + c * (BRICK_W + BRICK_GAP_X),
                           BRICK_OFF_Y + r * (BRICK_H + BRICK_GAP_Y));
            lv_obj_set_size(b, BRICK_W, BRICK_H);
            lv_obj_set_style_bg_color(b, lv_color_hex(s_row_colors[r]), 0);
            lv_obj_set_style_border_width(b, 0, 0);
            lv_obj_set_style_radius(b, 3, 0);
            lv_obj_remove_flag(b, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
            s_bricks[r][c] = b;
        }
    }

    /* Paddle */
    s_paddle = lv_obj_create(s_field);
    lv_obj_set_size(s_paddle, PADDLE_W, PADDLE_H);
    lv_obj_set_style_bg_color(s_paddle, lv_color_hex(0x38BDF8), 0);
    lv_obj_set_style_border_width(s_paddle, 0, 0);
    lv_obj_set_style_radius(s_paddle, 5, 0);
    lv_obj_remove_flag(s_paddle, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    /* Ball */
    s_ball = lv_obj_create(s_field);
    lv_obj_set_size(s_ball, BALL_SIZE, BALL_SIZE);
    lv_obj_set_style_bg_color(s_ball, lv_color_hex(0xF8FAFC), 0);
    lv_obj_set_style_border_width(s_ball, 0, 0);
    lv_obj_set_style_radius(s_ball, LV_RADIUS_CIRCLE, 0);
    lv_obj_remove_flag(s_ball, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    /* Launch Hint */
    s_hint_lbl = lv_label_create(s_field);
    lv_label_set_text(s_hint_lbl, "Drag paddle & release to launch");
    lv_obj_set_style_text_font(s_hint_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_hint_lbl, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(s_hint_lbl, LV_ALIGN_CENTER, 0, 34);

    /* Game Over Overlay */
    s_overlay = lv_obj_create(s_field);
    lv_obj_set_size(s_overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(s_overlay, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_80, 0);
    lv_obj_set_style_border_width(s_overlay, 0, 0);
    lv_obj_set_style_radius(s_overlay, 6, 0);
    lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *ot = lv_label_create(s_overlay);
    lv_label_set_text(ot, "GAME OVER");
    lv_obj_set_style_text_font(ot, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(ot, lv_color_hex(0xF87171), 0);
    lv_obj_align(ot, LV_ALIGN_CENTER, 0, -26);

    s_overlay_sub = lv_label_create(s_overlay);
    lv_obj_set_style_text_font(s_overlay_sub, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_overlay_sub, lv_color_hex(0xE2E8F0), 0);
    lv_obj_align(s_overlay_sub, LV_ALIGN_CENTER, 0, 4);

    lv_obj_t *again = lv_button_create(s_overlay);
    lv_obj_set_size(again, 110, 34);
    lv_obj_align(again, LV_ALIGN_CENTER, 0, 44);
    lv_obj_set_style_bg_color(again, lv_color_hex(0x06B6D4), 0);
    lv_obj_set_style_radius(again, 8, 0);
    lv_obj_add_event_cb(again, again_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *al = lv_label_create(again);
    lv_label_set_text(al, "Play Again");
    lv_obj_set_style_text_color(al, lv_color_hex(0x0F172A), 0);
    lv_obj_center(al);

    reset_game();
    s_timer = lv_timer_create(game_tick_cb, 20, NULL);
}

void app_game_breakout_close(void)
{
    if (s_timer != NULL) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_field = NULL;
    s_paddle = NULL;
    s_ball = NULL;
    s_hdr_lbl = NULL;
    s_best_lbl = NULL;
    s_lives_lbl = NULL;
    s_pause_lbl = NULL;
    s_hint_lbl = NULL;
    s_overlay = NULL;
    s_overlay_sub = NULL;
}

#else

void app_game_breakout_open(void) {}
void app_game_breakout_close(void) {}

#endif
