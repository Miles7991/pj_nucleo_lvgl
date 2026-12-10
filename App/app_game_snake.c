#include "app_game_snake.h"
#include "app_config.h"

#if (APP_ACTIVE_MODE == APP_MODE_MINI_HUB)

#include "app_launcher.h"
#include "app_storage.h"
#include "main.h"
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

#define SNAKE_COLS      18
#define SNAKE_ROWS      14
#define CELL_PX         12
#define FIELD_W         (SNAKE_COLS * CELL_PX)  /* 216 */
#define FIELD_H         (SNAKE_ROWS * CELL_PX)  /* 168 */
#define SNAKE_MAX_LEN   96
#define SWIPE_MIN_PX    16

typedef enum {
    DIR_UP = 0,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT,
} snake_dir_t;

typedef struct {
    int8_t    x;
    int8_t    y;
    lv_obj_t *obj;
} snake_seg_t;

static lv_timer_t *s_timer = NULL;
static lv_obj_t   *s_field = NULL;
static lv_obj_t   *s_food_obj = NULL;
static lv_obj_t   *s_hdr_lbl = NULL;
static lv_obj_t   *s_pause_lbl = NULL;
static lv_obj_t   *s_overlay = NULL;
static lv_obj_t   *s_overlay_sub = NULL;

static snake_seg_t s_segs[SNAKE_MAX_LEN];
static uint16_t    s_len = 0;
static int8_t      s_food_x = 0;
static int8_t      s_food_y = 0;
static snake_dir_t s_dir = DIR_RIGHT;
static snake_dir_t s_next_dir = DIR_RIGHT;
static uint32_t    s_score = 0;
static uint32_t    s_best = 0;
static bool        s_paused = false;
static bool        s_game_over = false;
static lv_point_t  s_press_pt;
static bool        s_pressing = false;

static uint32_t s_rng = 0x5A4A1234U;
static uint32_t rng_next(void)
{
    s_rng ^= HAL_GetTick();
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static void update_hud(void)
{
    if (s_hdr_lbl != NULL) {
        lv_label_set_text_fmt(s_hdr_lbl, "SC:%lu B:%lu",
                              (unsigned long)s_score, (unsigned long)s_best);
    }
}

static lv_obj_t *create_cell_obj(int8_t gx, int8_t gy, uint32_t color_hex, int32_t radius)
{
    lv_obj_t *o = lv_obj_create(s_field);
    lv_obj_set_pos(o, gx * CELL_PX + 1, gy * CELL_PX + 1);
    lv_obj_set_size(o, CELL_PX - 2, CELL_PX - 2);
    lv_obj_set_style_bg_color(o, lv_color_hex(color_hex), 0);
    lv_obj_set_style_border_width(o, 0, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static bool cell_occupied(int8_t x, int8_t y)
{
    for (uint16_t i = 0; i < s_len; i++) {
        if (s_segs[i].x == x && s_segs[i].y == y) {
            return true;
        }
    }
    return false;
}

static void spawn_food(void)
{
    for (int tries = 0; tries < 64; tries++) {
        int8_t fx = (int8_t)(rng_next() % SNAKE_COLS);
        int8_t fy = (int8_t)(rng_next() % SNAKE_ROWS);
        if (!cell_occupied(fx, fy)) {
            s_food_x = fx;
            s_food_y = fy;
            lv_obj_set_pos(s_food_obj, fx * CELL_PX + 1, fy * CELL_PX + 1);
            return;
        }
    }
    /* Deterministic scan fallback */
    for (int8_t y = 0; y < SNAKE_ROWS; y++) {
        for (int8_t x = 0; x < SNAKE_COLS; x++) {
            if (!cell_occupied(x, y)) {
                s_food_x = x;
                s_food_y = y;
                lv_obj_set_pos(s_food_obj, x * CELL_PX + 1, y * CELL_PX + 1);
                return;
            }
        }
    }
}

static void queue_dir(snake_dir_t d)
{
    if ((s_dir == DIR_UP && d == DIR_DOWN) ||
        (s_dir == DIR_DOWN && d == DIR_UP) ||
        (s_dir == DIR_LEFT && d == DIR_RIGHT) ||
        (s_dir == DIR_RIGHT && d == DIR_LEFT)) {
        return;
    }
    s_next_dir = d;
}

static void clear_segments(void)
{
    for (uint16_t i = 0; i < s_len; i++) {
        if (s_segs[i].obj != NULL) {
            lv_obj_delete(s_segs[i].obj);
            s_segs[i].obj = NULL;
        }
    }
    s_len = 0;
}

static void reset_game(void)
{
    clear_segments();

    app_highscores_t sc;
    app_storage_get_scores(&sc);
    s_best = sc.best_snake;

    s_score = 0;
    s_dir = DIR_RIGHT;
    s_next_dir = DIR_RIGHT;
    s_paused = false;
    s_game_over = false;

    if (s_pause_lbl != NULL) {
        lv_label_set_text(s_pause_lbl, "II");
    }
    if (s_overlay != NULL) {
        lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    }

    /* Initial 3-segment snake */
    int8_t start_x = 6;
    int8_t start_y = SNAKE_ROWS / 2;
    s_len = 3;
    for (uint16_t i = 0; i < s_len; i++) {
        s_segs[i].x = (int8_t)(start_x - i);
        s_segs[i].y = start_y;
        s_segs[i].obj = create_cell_obj(s_segs[i].x, s_segs[i].y,
                                        (i == 0) ? 0x4ADE80U : 0x10B981U,
                                        (i == 0) ? 4 : 2);
    }

    spawn_food();
    update_hud();
    if (s_timer != NULL) {
        lv_timer_set_period(s_timer, 210);
    }
}

static void snake_tick_cb(lv_timer_t *t)
{
    (void)t;
    if (s_paused || s_game_over) {
        return;
    }

    s_dir = s_next_dir;
    int8_t nx = s_segs[0].x;
    int8_t ny = s_segs[0].y;

    if (s_dir == DIR_UP)         ny--;
    else if (s_dir == DIR_DOWN)  ny++;
    else if (s_dir == DIR_LEFT)  nx--;
    else                         nx++;

    /* Wall collision */
    if (nx < 0 || nx >= SNAKE_COLS || ny < 0 || ny >= SNAKE_ROWS) {
        s_game_over = true;
    } else {
        /* Self collision (tail vacates unless eating) */
        bool eating = (nx == s_food_x && ny == s_food_y);
        uint16_t check_len = eating ? s_len : (uint16_t)(s_len - 1U);
        for (uint16_t i = 0; i < check_len; i++) {
            if (s_segs[i].x == nx && s_segs[i].y == ny) {
                s_game_over = true;
                break;
            }
        }
    }

    if (s_game_over) {
        if (s_overlay != NULL) {
            lv_label_set_text_fmt(s_overlay_sub, "Score: %lu  Best: %lu",
                                  (unsigned long)s_score, (unsigned long)s_best);
            lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(s_overlay);
        }
        return;
    }

    bool eating = (nx == s_food_x && ny == s_food_y);

    /* Recolor previous head to body color */
    lv_obj_set_style_bg_color(s_segs[0].obj, lv_color_hex(0x10B981), 0);
    lv_obj_set_style_radius(s_segs[0].obj, 2, 0);

    if (eating && s_len < SNAKE_MAX_LEN) {
        /* Shift right and allocate new head */
        for (uint16_t i = s_len; i > 0; i--) {
            s_segs[i] = s_segs[i - 1];
        }
        s_len++;
        s_segs[0].x = nx;
        s_segs[0].y = ny;
        s_segs[0].obj = create_cell_obj(nx, ny, 0x4ADE80U, 4);
    } else {
        /* Reuse tail object as new head (only 2 dirty rects!) */
        lv_obj_t *tail_obj = s_segs[s_len - 1U].obj;
        for (uint16_t i = (uint16_t)(s_len - 1U); i > 0; i--) {
            s_segs[i] = s_segs[i - 1];
        }
        s_segs[0].x = nx;
        s_segs[0].y = ny;
        s_segs[0].obj = tail_obj;
        lv_obj_set_pos(tail_obj, nx * CELL_PX + 1, ny * CELL_PX + 1);
        lv_obj_set_style_bg_color(tail_obj, lv_color_hex(0x4ADE80), 0);
        lv_obj_set_style_radius(tail_obj, 4, 0);
    }

    if (eating) {
        s_score += 10U;
        if (s_score > s_best) {
            s_best = s_score;
            app_storage_update_snake(s_best);
        }
        spawn_food();
        update_hud();

        /* Gradually accelerate from 210ms down to 105ms */
        uint32_t period = 210U;
        uint32_t step = (s_score / 20U) * 10U;
        period = (step < 105U) ? (210U - step) : 105U;
        lv_timer_set_period(s_timer, period);
    }
}

static void field_touch_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL) return;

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
                queue_dir((dx < 0) ? DIR_LEFT : DIR_RIGHT);
            } else {
                queue_dir((dy < 0) ? DIR_UP : DIR_DOWN);
            }
        }
    }
}

static void dpad_btn_cb(lv_event_t *e)
{
    snake_dir_t d = (snake_dir_t)(uintptr_t)lv_event_get_user_data(e);
    queue_dir(d);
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
        lv_label_set_text(s_pause_lbl, s_paused ? LV_SYMBOL_PLAY : "II");
    }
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

static void create_dpad_btn(lv_obj_t *parent, int32_t x, int32_t y, const char *txt, snake_dir_t dir)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, 60, 30);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x10B981), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(b, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, dpad_btn_cb, LV_EVENT_PRESSED, (void *)(uintptr_t)dir);

    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
    lv_obj_center(l);
}

void app_game_snake_open(void)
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
    lv_obj_set_style_text_color(s_hdr_lbl, lv_color_hex(0x34D399), 0);
    lv_obj_center(s_hdr_lbl);

    lv_obj_t *rst = lv_button_create(hdr);
    lv_obj_set_size(rst, 46, 24);
    lv_obj_align(rst, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(rst, lv_color_hex(0x059669), 0);
    lv_obj_set_style_radius(rst, 6, 0);
    lv_obj_set_style_shadow_width(rst, 0, 0);
    lv_obj_add_event_cb(rst, reset_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rl = lv_label_create(rst);
    lv_label_set_text(rl, "New");
    lv_obj_set_style_text_font(rl, &lv_font_montserrat_12, 0);
    lv_obj_center(rl);

    /* Grid Playfield (216x168 at x=12, y=40) */
    s_field = lv_obj_create(scr);
    lv_obj_set_pos(s_field, 12, 40);
    lv_obj_set_size(s_field, FIELD_W, FIELD_H);
    lv_obj_set_style_bg_color(s_field, lv_color_hex(0x020617), 0);
    lv_obj_set_style_border_color(s_field, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(s_field, 1, 0);
    lv_obj_set_style_radius(s_field, 6, 0);
    lv_obj_set_style_pad_all(s_field, 0, 0);
    lv_obj_remove_flag(s_field, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_field, field_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(s_field, field_touch_cb, LV_EVENT_RELEASED, NULL);

    /* Food dot */
    s_food_obj = create_cell_obj(0, 0, 0xF43F5EU, LV_RADIUS_CIRCLE);

    /* Compact D-Pad below playfield (y=214..312) */
    create_dpad_btn(scr, 90,  214, LV_SYMBOL_UP,    DIR_UP);
    create_dpad_btn(scr, 22,  248, LV_SYMBOL_LEFT,  DIR_LEFT);
    create_dpad_btn(scr, 158, 248, LV_SYMBOL_RIGHT, DIR_RIGHT);
    create_dpad_btn(scr, 90,  282, LV_SYMBOL_DOWN,  DIR_DOWN);

    lv_obj_t *pbtn = lv_button_create(scr);
    lv_obj_set_pos(pbtn, 90, 248);
    lv_obj_set_size(pbtn, 60, 30);
    lv_obj_set_style_bg_color(pbtn, lv_color_hex(0x334155), 0);
    lv_obj_set_style_radius(pbtn, 8, 0);
    lv_obj_set_style_shadow_width(pbtn, 0, 0);
    lv_obj_add_event_cb(pbtn, pause_btn_cb, LV_EVENT_CLICKED, NULL);
    s_pause_lbl = lv_label_create(pbtn);
    lv_label_set_text(s_pause_lbl, "II");
    lv_obj_set_style_text_font(s_pause_lbl, &lv_font_montserrat_12, 0);
    lv_obj_center(s_pause_lbl);

    /* Game Over Overlay inside field */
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
    lv_obj_align(ot, LV_ALIGN_CENTER, 0, -24);

    s_overlay_sub = lv_label_create(s_overlay);
    lv_obj_set_style_text_font(s_overlay_sub, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_overlay_sub, lv_color_hex(0xE2E8F0), 0);
    lv_obj_align(s_overlay_sub, LV_ALIGN_CENTER, 0, 4);

    lv_obj_t *again = lv_button_create(s_overlay);
    lv_obj_set_size(again, 100, 32);
    lv_obj_align(again, LV_ALIGN_CENTER, 0, 38);
    lv_obj_set_style_bg_color(again, lv_color_hex(0x10B981), 0);
    lv_obj_set_style_radius(again, 8, 0);
    lv_obj_add_event_cb(again, reset_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *al = lv_label_create(again);
    lv_label_set_text(al, "Play Again");
    lv_obj_set_style_text_font(al, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(al, lv_color_hex(0x0F172A), 0);
    lv_obj_center(al);

    s_timer = lv_timer_create(snake_tick_cb, 210, NULL);
    reset_game();
}

void app_game_snake_close(void)
{
    if (s_timer != NULL) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    s_len = 0;
    s_field = NULL;
    s_food_obj = NULL;
    s_hdr_lbl = NULL;
    s_pause_lbl = NULL;
    s_overlay = NULL;
    s_overlay_sub = NULL;
    s_pressing = false;
}

#else

void app_game_snake_open(void) {}
void app_game_snake_close(void) {}

#endif
