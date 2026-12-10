#include "app_game_maze3d.h"
#include "app_config.h"

#if (APP_ACTIVE_MODE == APP_MODE_MINI_HUB)

#include "app_gfx.h"
#include "app_launcher.h"
#include "app_storage.h"
#include "main.h"
#include "lvgl.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define VIEW_X          8
#define VIEW_Y          40
#define VIEW_W          224
#define VIEW_H          176
#define STRIP_H         16
#define RAY_COLS        (VIEW_W / 2)    /* 112 rays, 2px per column */

#define MAZE_SIZE       11              /* Must be odd */
#define MM_CELL         5               /* 5x5 px per cell -> 55x55 minimap */
#define MM_X            (VIEW_W - MAZE_SIZE * MM_CELL - 4)
#define MM_Y            4

typedef struct {
    int16_t  top;
    int16_t  bot;
    uint16_t color;
    uint16_t trim_color;
    uint8_t  wall_type;
} ray_col_t;

static uint8_t     s_map[MAZE_SIZE][MAZE_SIZE];
static ray_col_t   s_cols[RAY_COLS];
static float       s_px = 1.5f;
static float       s_py = 1.5f;
static float       s_dir_x = 1.0f;
static float       s_dir_y = 0.0f;
static float       s_plane_x = 0.0f;
static float       s_plane_y = 0.66f;

static uint32_t    s_level = 1;
static uint32_t    s_best_level = 1;
static uint32_t    s_frame_cnt = 0;
static uint8_t     s_win_flash = 0;
static bool        s_show_map = true;
static uint8_t     s_btn_mask = 0;      /* bit0=FWD, bit1=BACK, bit2=LEFT, bit3=RIGHT */
static bool        s_drag_active = false;
static int32_t     s_drag_last_x = 0;

static lv_timer_t *s_timer = NULL;
static lv_obj_t   *s_hdr_lbl = NULL;
static lv_obj_t   *s_map_btn_lbl = NULL;

static uint32_t s_rng = 0x3D4A2E71U;
static uint32_t rng_next(void)
{
    s_rng ^= HAL_GetTick();
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static void rotate_player(float ang)
{
    float ca = cosf(ang);
    float sa = sinf(ang);
    float old_dx = s_dir_x;
    s_dir_x = s_dir_x * ca - s_dir_y * sa;
    s_dir_y = old_dx * sa + s_dir_y * ca;

    float old_px = s_plane_x;
    s_plane_x = s_plane_x * ca - s_plane_y * sa;
    s_plane_y = old_px * sa + s_plane_y * ca;
}

static void generate_maze(void)
{
    /* Fill all cells with varied tech wall materials (1..3) */
    for (int y = 0; y < MAZE_SIZE; y++) {
        for (int x = 0; x < MAZE_SIZE; x++) {
            uint8_t mat = (uint8_t)(1U + ((x + y * 2) % 3U));
            s_map[y][x] = mat;
        }
    }

    /* Iterative randomized DFS carver */
    int8_t stack_x[MAZE_SIZE * MAZE_SIZE];
    int8_t stack_y[MAZE_SIZE * MAZE_SIZE];
    int top = 0;

    s_map[1][1] = 0;
    stack_x[top] = 1;
    stack_y[top] = 1;
    top++;

    static const int8_t dx[4] = {0, 0, -2, 2};
    static const int8_t dy[4] = {-2, 2, 0, 0};

    while (top > 0) {
        int8_t cx = stack_x[top - 1];
        int8_t cy = stack_y[top - 1];

        uint8_t dirs[4] = {0, 1, 2, 3};
        for (int i = 3; i > 0; i--) {
            int j = (int)(rng_next() % (uint32_t)(i + 1));
            uint8_t tmp = dirs[i];
            dirs[i] = dirs[j];
            dirs[j] = tmp;
        }

        bool carved = false;
        for (int i = 0; i < 4; i++) {
            int8_t nx = (int8_t)(cx + dx[dirs[i]]);
            int8_t ny = (int8_t)(cy + dy[dirs[i]]);
            if (nx > 0 && nx < MAZE_SIZE - 1 && ny > 0 && ny < MAZE_SIZE - 1 && s_map[ny][nx] != 0) {
                s_map[cy + dy[dirs[i]] / 2][cx + dx[dirs[i]] / 2] = 0;
                s_map[ny][nx] = 0;
                stack_x[top] = nx;
                stack_y[top] = ny;
                top++;
                carved = true;
                break;
            }
        }
        if (!carved) {
            top--;
        }
    }

    /* Open 2 extra shortcuts so exploration feels fluid */
    for (int k = 0; k < 2; k++) {
        int rx = 2 + (int)(rng_next() % (MAZE_SIZE - 4));
        int ry = 2 + (int)(rng_next() % (MAZE_SIZE - 4));
        if (((rx ^ ry) & 1) != 0) {
            s_map[ry][rx] = 0;
        }
    }

    /* Place Exit Portal at bottom-right corner wall adjacent to (MAZE_SIZE-2, MAZE_SIZE-2) */
    s_map[MAZE_SIZE - 2][MAZE_SIZE - 2] = 0;
    s_map[MAZE_SIZE - 1][MAZE_SIZE - 2] = 9;
    s_map[MAZE_SIZE - 2][MAZE_SIZE - 1] = 9;

    /* Spawn player at (1.5, 1.5) facing open corridor */
    s_px = 1.5f;
    s_py = 1.5f;
    if (s_map[1][2] == 0) {
        s_dir_x = 1.0f; s_dir_y = 0.0f;
        s_plane_x = 0.0f; s_plane_y = 0.66f;
    } else {
        s_dir_x = 0.0f; s_dir_y = 1.0f;
        s_plane_x = -0.66f; s_plane_y = 0.0f;
    }
}

static void update_hud(void)
{
    if (s_hdr_lbl != NULL) {
        lv_label_set_text_fmt(s_hdr_lbl, "LV:%lu  BEST:%lu",
                              (unsigned long)s_level, (unsigned long)s_best_level);
    }
}

static void cast_all_rays(void)
{
    /* Pulsing glow factor for exit portal */
    float pulse = 0.72f + 0.28f * sinf((float)s_frame_cnt * 0.22f);

    for (int col = 0; col < RAY_COLS; col++) {
        float cam_x = 2.0f * (float)col / (float)RAY_COLS - 1.0f;
        float rdx = s_dir_x + s_plane_x * cam_x;
        float rdy = s_dir_y + s_plane_y * cam_x;

        int map_x = (int)s_px;
        int map_y = (int)s_py;

        float ddx = (rdx == 0.0f) ? 1e6f : fabsf(1.0f / rdx);
        float ddy = (rdy == 0.0f) ? 1e6f : fabsf(1.0f / rdy);

        int step_x, step_y;
        float side_x, side_y;

        if (rdx < 0.0f) {
            step_x = -1;
            side_x = (s_px - (float)map_x) * ddx;
        } else {
            step_x = 1;
            side_x = ((float)map_x + 1.0f - s_px) * ddx;
        }
        if (rdy < 0.0f) {
            step_y = -1;
            side_y = (s_py - (float)map_y) * ddy;
        } else {
            step_y = 1;
            side_y = ((float)map_y + 1.0f - s_py) * ddy;
        }

        uint8_t hit = 0;
        int side = 0;
        for (int iter = 0; iter < 24; iter++) {
            if (side_x < side_y) {
                side_x += ddx;
                map_x += step_x;
                side = 0;
            } else {
                side_y += ddy;
                map_y += step_y;
                side = 1;
            }
            if (map_x < 0 || map_x >= MAZE_SIZE || map_y < 0 || map_y >= MAZE_SIZE) {
                hit = 1;
                break;
            }
            if (s_map[map_y][map_x] != 0) {
                hit = s_map[map_y][map_x];
                break;
            }
        }

        float dist = (side == 0) ? (side_x - ddx) : (side_y - ddy);
        if (dist < 0.12f) dist = 0.12f;

        int line_h = (int)((float)VIEW_H / dist);
        int top = (VIEW_H - line_h) / 2;
        int bot = (VIEW_H + line_h) / 2;
        if (top < 0) top = 0;
        if (bot >= VIEW_H) bot = VIEW_H - 1;

        /* Tile edge seam detection for crisp architectural feel */
        float wall_x = (side == 0) ? (s_py + dist * rdy) : (s_px + dist * rdx);
        wall_x -= floorf(wall_x);
        bool is_seam = (wall_x < 0.045f || wall_x > 0.955f);

        /* Distance fog + directional N/S vs E/W shading */
        float fog = 1.0f / (1.0f + dist * 0.34f);
        if (side == 1) fog *= 0.72f;
        if (is_seam)   fog *= 0.45f;

        uint8_t r = 20, g = 210, b = 245;
        if (hit == 2) {
            r = 124; g = 100; b = 250; /* Cyber Indigo */
        } else if (hit == 3) {
            r = 245; g = 158; b = 24;  /* Neon Amber */
        } else if (hit == 9) {
            r = 32;  g = 255; b = 148; /* Exit Portal Emerald */
            fog = (0.35f + 0.65f * fog) * pulse;
        }

        uint16_t shade = (uint16_t)(fog * 255.0f);
        if (shade < 22U) shade = 22U;
        if (shade > 255U) shade = 255U;

        s_cols[col].top = (int16_t)top;
        s_cols[col].bot = (int16_t)bot;
        s_cols[col].color = gfx_rgb_shaded(r, g, b, shade);
        s_cols[col].trim_color = gfx_rgb_shaded(r, g, b, (uint16_t)(shade / 2U));
        s_cols[col].wall_type = hit;
    }
}

static void render_strip(const gfx_strip_t *s, void *user_data)
{
    (void)user_data;

    int16_t half_h = s->h / 2;

    /* Fill ceiling & floor gradients row-by-row */
    for (int16_t ly = 0; ly < s->sh; ly++) {
        int16_t py = (int16_t)(s->y0 + ly);
        uint16_t bg;
        if (s_win_flash > 0U) {
            bg = gfx_rgb(16, 185, 129);
        } else if (py < half_h) {
            uint8_t t = (uint8_t)((half_h - py) * 28 / half_h);
            bg = gfx_rgb((uint8_t)(8 + t / 3), (uint8_t)(12 + t / 2), (uint8_t)(30 + t));
        } else {
            uint8_t t = (uint8_t)((py - half_h) * 34 / half_h);
            bg = gfx_rgb((uint8_t)(10 + t / 2), (uint8_t)(16 + t / 2), (uint8_t)(28 + t));
        }

        uint16_t *row = &s->buf[ly * s->w];
        for (int16_t x = 0; x < s->w; x++) {
            row[x] = bg;
        }

        /* Paint all raycasted 2px-wide wall columns intersecting this row */
        if (s_win_flash == 0U) {
            for (int col = 0; col < RAY_COLS; col++) {
                const ray_col_t *rc = &s_cols[col];
                if (py >= rc->top && py <= rc->bot) {
                    uint16_t c = (py == rc->top || py == rc->bot) ? rc->trim_color : rc->color;
                    row[col * 2] = c;
                    row[col * 2 + 1] = c;
                }
            }
        }
    }

    /* Draw subtle crosshair at viewport center */
    gfx_hline(s, (int16_t)(VIEW_W / 2 - 4), (int16_t)(VIEW_H / 2), 9, gfx_rgb(148, 163, 184));
    gfx_vline(s, (int16_t)(VIEW_W / 2), (int16_t)(VIEW_H / 2 - 4), 9, gfx_rgb(148, 163, 184));

    /* Draw Mini-Map Radar in top-right corner */
    if (s_show_map && s->y0 < (MM_Y + MAZE_SIZE * MM_CELL + 4)) {
        int16_t mw = MAZE_SIZE * MM_CELL;
        gfx_fill_rect(s, (int16_t)(MM_X - 1), (int16_t)(MM_Y - 1),
                      (int16_t)(mw + 2), (int16_t)(mw + 2), gfx_rgb(15, 23, 42));
        gfx_draw_rect(s, (int16_t)(MM_X - 1), (int16_t)(MM_Y - 1),
                      (int16_t)(mw + 2), (int16_t)(mw + 2), gfx_rgb(56, 189, 248));

        for (int y = 0; y < MAZE_SIZE; y++) {
            for (int x = 0; x < MAZE_SIZE; x++) {
                uint8_t cell = s_map[y][x];
                if (cell != 0U) {
                    uint16_t mc = (cell == 9U) ? gfx_rgb(52, 211, 153) : gfx_rgb(51, 65, 85);
                    gfx_fill_rect(s, (int16_t)(MM_X + x * MM_CELL),
                                  (int16_t)(MM_Y + y * MM_CELL),
                                  MM_CELL, MM_CELL, mc);
                }
            }
        }

        /* Player marker & facing line */
        int16_t mx = (int16_t)(MM_X + (int16_t)(s_px * MM_CELL));
        int16_t my = (int16_t)(MM_Y + (int16_t)(s_py * MM_CELL));
        int16_t lx = (int16_t)(mx + (int16_t)(s_dir_x * 7.0f));
        int16_t ly = (int16_t)(my + (int16_t)(s_dir_y * 7.0f));
        gfx_draw_line(s, mx, my, lx, ly, gfx_rgb(56, 189, 248));
        gfx_fill_rect(s, (int16_t)(mx - 1), (int16_t)(my - 1), 3, 3, gfx_rgb(250, 204, 21));
    }
}

static void try_move(float step)
{
    float nx = s_px + s_dir_x * step;
    float ny = s_py + s_dir_y * step;
    const float margin = 0.24f;

    float cx = (step >= 0.0f) ? (nx + ((s_dir_x >= 0.0f) ? margin : -margin))
                              : (nx + ((s_dir_x >= 0.0f) ? -margin : margin));
    float cy = (step >= 0.0f) ? (ny + ((s_dir_y >= 0.0f) ? margin : -margin))
                              : (ny + ((s_dir_y >= 0.0f) ? -margin : margin));

    int ix = (int)cx;
    int iy = (int)s_py;
    if (ix >= 0 && ix < MAZE_SIZE && iy >= 0 && iy < MAZE_SIZE) {
        if (s_map[iy][ix] == 0) {
            s_px = nx;
        } else if (s_map[iy][ix] == 9) {
            s_win_flash = 6U;
        }
    }

    ix = (int)s_px;
    iy = (int)cy;
    if (ix >= 0 && ix < MAZE_SIZE && iy >= 0 && iy < MAZE_SIZE) {
        if (s_map[iy][ix] == 0) {
            s_py = ny;
        } else if (s_map[iy][ix] == 9) {
            s_win_flash = 6U;
        }
    }

    /* Also check standing in exit alcove cell */
    if ((int)s_px == MAZE_SIZE - 2 && (int)s_py == MAZE_SIZE - 2) {
        float dist_exit = fabsf(s_px - (float)(MAZE_SIZE - 2) - 0.5f) +
                          fabsf(s_py - (float)(MAZE_SIZE - 2) - 0.5f);
        if (dist_exit < 0.35f) {
            s_win_flash = 6U;
        }
    }
}

static void tick_cb(lv_timer_t *t)
{
    (void)t;
    s_frame_cnt++;

    if (s_win_flash > 0U) {
        s_win_flash--;
        if (s_win_flash == 0U) {
            s_level++;
            if (s_level > s_best_level) {
                s_best_level = s_level;
                app_storage_update_maze3d(s_best_level);
            }
            generate_maze();
            update_hud();
        }
    } else {
        if (s_btn_mask & 0x01U) try_move(0.11f);
        if (s_btn_mask & 0x02U) try_move(-0.09f);
        if (s_btn_mask & 0x04U) rotate_player(-0.085f);
        if (s_btn_mask & 0x08U) rotate_player(0.085f);
    }

    cast_all_rays();
    app_gfx_render(render_strip, NULL);
}

static void view_touch_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL) return;

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    if (code == LV_EVENT_PRESSED) {
        s_drag_active = true;
        s_drag_last_x = pt.x;
    } else if (code == LV_EVENT_PRESSING && s_drag_active) {
        int32_t dx = pt.x - s_drag_last_x;
        s_drag_last_x = pt.x;
        if (dx != 0) {
            rotate_player((float)dx * 0.016f);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        s_drag_active = false;
    }
}

static void ctrl_hold_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    uint8_t bit = (uint8_t)(uintptr_t)lv_event_get_user_data(e);

    if (code == LV_EVENT_PRESSED) {
        s_btn_mask |= bit;
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        s_btn_mask &= (uint8_t)(~bit);
    }
}

static void map_toggle_cb(lv_event_t *e)
{
    (void)e;
    s_show_map = !s_show_map;
    if (s_map_btn_lbl != NULL) {
        lv_label_set_text(s_map_btn_lbl, s_show_map ? "Map:ON" : "Map:OFF");
    }
}

static void new_maze_cb(lv_event_t *e)
{
    (void)e;
    s_win_flash = 0;
    generate_maze();
}

static void back_btn_cb(lv_event_t *e)
{
    (void)e;
    app_launcher_show_home();
}

static lv_obj_t *make_ctrl_btn(lv_obj_t *parent, int32_t x, int32_t y, int32_t w, int32_t h,
                               uint32_t bg_hex, const char *txt, uint8_t hold_bit)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_bg_color(b, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x06B6D4), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(b, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);

    if (hold_bit != 0U) {
        lv_obj_add_event_cb(b, ctrl_hold_cb, LV_EVENT_PRESSED, (void *)(uintptr_t)hold_bit);
        lv_obj_add_event_cb(b, ctrl_hold_cb, LV_EVENT_RELEASED, (void *)(uintptr_t)hold_bit);
        lv_obj_add_event_cb(b, ctrl_hold_cb, LV_EVENT_PRESS_LOST, (void *)(uintptr_t)hold_bit);
    }

    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
    lv_obj_center(l);
    return b;
}

void app_game_maze3d_open(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0F172A), 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Header Bar */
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
    lv_obj_set_style_text_color(s_hdr_lbl, lv_color_hex(0x38BDF8), 0);
    lv_obj_center(s_hdr_lbl);

    lv_obj_t *nb = lv_button_create(hdr);
    lv_obj_set_size(nb, 46, 24);
    lv_obj_align(nb, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(nb, lv_color_hex(0x0284C7), 0);
    lv_obj_set_style_radius(nb, 6, 0);
    lv_obj_set_style_shadow_width(nb, 0, 0);
    lv_obj_add_event_cb(nb, new_maze_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *nl = lv_label_create(nb);
    lv_label_set_text(nl, "New");
    lv_obj_set_style_text_font(nl, &lv_font_montserrat_12, 0);
    lv_obj_center(nl);

    /* Viewport frame & transparent touch catcher */
    lv_obj_t *frame = lv_obj_create(scr);
    lv_obj_set_pos(frame, VIEW_X - 2, VIEW_Y - 2);
    lv_obj_set_size(frame, VIEW_W + 4, VIEW_H + 4);
    lv_obj_set_style_bg_opa(frame, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(frame, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(frame, 2, 0);
    lv_obj_set_style_radius(frame, 4, 0);
    lv_obj_set_style_pad_all(frame, 0, 0);
    lv_obj_remove_flag(frame, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(frame, view_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(frame, view_touch_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(frame, view_touch_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(frame, view_touch_cb, LV_EVENT_PRESS_LOST, NULL);

    /* Control Deck (y=224..312) */
    make_ctrl_btn(scr, 10,  224, 68, 40, 0x1E293B, LV_SYMBOL_LEFT " Turn",  0x04U);
    make_ctrl_btn(scr, 86,  224, 68, 40, 0x0E7490, LV_SYMBOL_UP " Fwd",     0x01U);
    make_ctrl_btn(scr, 162, 224, 68, 40, 0x1E293B, "Turn " LV_SYMBOL_RIGHT, 0x08U);

    lv_obj_t *mbtn = make_ctrl_btn(scr, 10, 270, 68, 38, 0x1E293B, "Map:ON", 0U);
    s_map_btn_lbl = lv_obj_get_child(mbtn, 0);
    lv_obj_add_event_cb(mbtn, map_toggle_cb, LV_EVENT_CLICKED, NULL);

    make_ctrl_btn(scr, 86, 270, 68, 38, 0x1E293B, LV_SYMBOL_DOWN " Back", 0x02U);

    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "Find green\nportal!");
    lv_obj_set_pos(hint, 166, 274);
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x34D399), 0);

    app_highscores_t sc;
    app_storage_get_scores(&sc);
    s_best_level = (sc.best_maze3d > 0U) ? sc.best_maze3d : 1U;
    s_level = 1;
    s_btn_mask = 0;
    s_win_flash = 0;
    s_show_map = true;
    s_frame_cnt = 0;

    generate_maze();
    update_hud();

    app_gfx_init(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, STRIP_H);
    s_timer = lv_timer_create(tick_cb, 30, NULL);
}

void app_game_maze3d_close(void)
{
    if (s_timer != NULL) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    app_gfx_deinit();
    s_btn_mask = 0;
    s_drag_active = false;
    s_hdr_lbl = NULL;
    s_map_btn_lbl = NULL;
}

#else

void app_game_maze3d_open(void) {}
void app_game_maze3d_close(void) {}

#endif
