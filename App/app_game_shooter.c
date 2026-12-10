#include "app_game_shooter.h"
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
#define VIEW_Y          54
#define VIEW_W          224
#define VIEW_H          240
#define STRIP_H         16

#define MAX_STARS       24
#define MAX_PBULLETS    18
#define MAX_EBULLETS    18
#define MAX_ENEMIES     10
#define MAX_SPARKS      32
#define MAX_DROPS       4

typedef struct {
    int16_t x;
    int16_t y;
    uint8_t spd;
} star_t;

typedef struct {
    float x, y;
    float vx, vy;
    bool  active;
} bullet_t;

typedef struct {
    float   x, y;
    float   vx, vy;
    uint8_t type;   /* 0=scout, 1=striker, 2=boss */
    int16_t hp;
    int16_t max_hp;
    uint8_t fire_cd;
    uint8_t phase;
    bool    active;
} enemy_t;

typedef struct {
    float   x, y;
    float   vx, vy;
    uint8_t life;
    uint8_t color_id;
} spark_t;

typedef struct {
    float   x, y;
    uint8_t kind;   /* 0=weapon up, 1=shield */
    bool    active;
} drop_t;

static star_t      s_stars[MAX_STARS];
static bullet_t    s_pbul[MAX_PBULLETS];
static bullet_t    s_ebul[MAX_EBULLETS];
static enemy_t     s_enemies[MAX_ENEMIES];
static spark_t     s_sparks[MAX_SPARKS];
static drop_t      s_drops[MAX_DROPS];

static float       s_px = VIEW_W * 0.5f;
static float       s_py = VIEW_H - 28.0f;
static uint8_t     s_hp = 3;
static uint8_t     s_weapon = 1;
static bool        s_shield = false;
static uint8_t     s_invuln = 0;
static uint32_t    s_score = 0;
static uint32_t    s_best = 0;
static uint16_t    s_kills = 0;
static uint8_t     s_wave = 1;
static bool        s_boss_alive = false;
static uint32_t    s_tick = 0;
static bool        s_paused = false;
static bool        s_game_over = false;

static lv_timer_t *s_timer = NULL;
static lv_obj_t   *s_hdr_lbl = NULL;
static lv_obj_t   *s_best_lbl = NULL;
static lv_obj_t   *s_hp_lbl = NULL;
static lv_obj_t   *s_pause_lbl = NULL;
static lv_obj_t   *s_overlay = NULL;
static lv_obj_t   *s_overlay_sub = NULL;

static uint32_t s_rng = 0x50ACE991U;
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
        lv_label_set_text_fmt(s_hdr_lbl, "SC:%lu W%u", (unsigned long)s_score, s_wave);
    }
    if (s_best_lbl != NULL) {
        lv_label_set_text_fmt(s_best_lbl, "BEST:%lu WP:%u%s",
                              (unsigned long)s_best, s_weapon, s_shield ? " [SH]" : "");
    }
    if (s_hp_lbl != NULL) {
        const char *h = (s_hp >= 3) ? "OOO" : (s_hp == 2) ? "OO" : (s_hp == 1) ? "O" : "-";
        lv_label_set_text_fmt(s_hp_lbl, "HP:%s", h);
    }
}

static void spawn_sparks(float x, float y, uint8_t count, uint8_t color_id)
{
    for (int i = 0; i < MAX_SPARKS && count > 0U; i++) {
        if (s_sparks[i].life == 0U) {
            float ang = (float)(rng_next() % 360U) * 0.017453f;
            float spd = 1.2f + (float)(rng_next() % 30U) * 0.12f;
            s_sparks[i].x = x;
            s_sparks[i].y = y;
            s_sparks[i].vx = cosf(ang) * spd;
            s_sparks[i].vy = sinf(ang) * spd;
            s_sparks[i].life = (uint8_t)(10U + (rng_next() % 10U));
            s_sparks[i].color_id = color_id;
            count--;
        }
    }
}

static void spawn_pbullet(float x, float y, float vx, float vy)
{
    for (int i = 0; i < MAX_PBULLETS; i++) {
        if (!s_pbul[i].active) {
            s_pbul[i].x = x;
            s_pbul[i].y = y;
            s_pbul[i].vx = vx;
            s_pbul[i].vy = vy;
            s_pbul[i].active = true;
            return;
        }
    }
}

static void spawn_ebullet(float x, float y, float vx, float vy)
{
    for (int i = 0; i < MAX_EBULLETS; i++) {
        if (!s_ebul[i].active) {
            s_ebul[i].x = x;
            s_ebul[i].y = y;
            s_ebul[i].vx = vx;
            s_ebul[i].vy = vy;
            s_ebul[i].active = true;
            return;
        }
    }
}

static void spawn_drop(float x, float y)
{
    for (int i = 0; i < MAX_DROPS; i++) {
        if (!s_drops[i].active) {
            s_drops[i].x = x;
            s_drops[i].y = y;
            s_drops[i].kind = (uint8_t)(rng_next() % 2U);
            s_drops[i].active = true;
            return;
        }
    }
}

static void spawn_enemy(uint8_t type)
{
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!s_enemies[i].active) {
            enemy_t *e = &s_enemies[i];
            e->active = true;
            e->type = type;
            e->phase = (uint8_t)(rng_next() & 0xFFU);
            if (type == 2U) {
                /* Wave Boss */
                e->x = VIEW_W * 0.5f;
                e->y = -24.0f;
                e->vx = 1.6f + 0.25f * (float)s_wave;
                e->vy = 1.0f;
                e->max_hp = (int16_t)(24 + s_wave * 10);
                e->hp = e->max_hp;
                e->fire_cd = 28U;
                s_boss_alive = true;
            } else if (type == 1U) {
                /* Striker */
                e->x = 20.0f + (float)(rng_next() % (VIEW_W - 40U));
                e->y = -14.0f;
                e->vx = 0.0f;
                e->vy = 1.5f + 0.12f * (float)s_wave;
                e->max_hp = (int16_t)(2 + s_wave / 2U);
                e->hp = e->max_hp;
                e->fire_cd = (uint8_t)(25U + (rng_next() % 25U));
            } else {
                /* Scout */
                e->x = 18.0f + (float)(rng_next() % (VIEW_W - 36U));
                e->y = -10.0f;
                e->vx = 0.0f;
                e->vy = 2.2f + 0.18f * (float)s_wave;
                e->max_hp = 1;
                e->hp = 1;
                e->fire_cd = 60U;
            }
            return;
        }
    }
}

static void add_score(uint32_t pts)
{
    s_score += pts;
    if (s_score > s_best) {
        s_best = s_score;
        app_storage_update_shooter(s_best);
    }
    update_hud();
}

static void damage_player(void)
{
    if (s_invuln > 0U) {
        return;
    }
    if (s_shield) {
        s_shield = false;
        s_invuln = 28U;
        spawn_sparks(s_px, s_py, 12U, 2U);
        update_hud();
        return;
    }

    spawn_sparks(s_px, s_py, 16U, 0U);
    if (s_hp > 1U) {
        s_hp--;
        if (s_weapon > 1U) s_weapon--;
        s_invuln = 42U;
        update_hud();
    } else {
        s_hp = 0;
        s_game_over = true;
        update_hud();
        if (s_overlay != NULL) {
            lv_label_set_text_fmt(s_overlay_sub, "Score: %lu  Best: %lu",
                                  (unsigned long)s_score, (unsigned long)s_best);
            lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void reset_game(void)
{
    memset(s_pbul, 0, sizeof(s_pbul));
    memset(s_ebul, 0, sizeof(s_ebul));
    memset(s_enemies, 0, sizeof(s_enemies));
    memset(s_sparks, 0, sizeof(s_sparks));
    memset(s_drops, 0, sizeof(s_drops));

    for (int i = 0; i < MAX_STARS; i++) {
        s_stars[i].x = (int16_t)(rng_next() % VIEW_W);
        s_stars[i].y = (int16_t)(rng_next() % VIEW_H);
        s_stars[i].spd = (uint8_t)(1U + (i % 3U));
    }

    app_highscores_t sc;
    app_storage_get_scores(&sc);
    s_best = sc.best_shooter;

    s_px = VIEW_W * 0.5f;
    s_py = VIEW_H - 30.0f;
    s_hp = 3;
    s_weapon = 1;
    s_shield = false;
    s_invuln = 20U;
    s_score = 0;
    s_kills = 0;
    s_wave = 1;
    s_boss_alive = false;
    s_tick = 0;
    s_paused = false;
    s_game_over = false;

    if (s_pause_lbl != NULL) {
        lv_label_set_text(s_pause_lbl, "Pause");
    }
    if (s_overlay != NULL) {
        lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    }
    update_hud();
}

static void step_game(void)
{
    s_tick++;
    if (s_invuln > 0U) s_invuln--;

    /* Scroll parallax stars */
    for (int i = 0; i < MAX_STARS; i++) {
        s_stars[i].y = (int16_t)(s_stars[i].y + s_stars[i].spd);
        if (s_stars[i].y >= VIEW_H) {
            s_stars[i].y = 0;
            s_stars[i].x = (int16_t)(rng_next() % VIEW_W);
        }
    }

    /* Auto-fire player weapons */
    if ((s_tick % 6U) == 0U) {
        if (s_weapon == 1U) {
            spawn_pbullet(s_px, s_py - 12.0f, 0.0f, -7.5f);
        } else if (s_weapon == 2U) {
            spawn_pbullet(s_px - 6.0f, s_py - 10.0f, 0.0f, -7.8f);
            spawn_pbullet(s_px + 6.0f, s_py - 10.0f, 0.0f, -7.8f);
        } else {
            spawn_pbullet(s_px, s_py - 12.0f, 0.0f, -8.2f);
            spawn_pbullet(s_px - 6.0f, s_py - 8.0f, -1.6f, -7.6f);
            spawn_pbullet(s_px + 6.0f, s_py - 8.0f, 1.6f, -7.6f);
        }
    }

    /* Spawn waves or boss */
    if (!s_boss_alive) {
        uint32_t spawn_period = (s_wave < 6U) ? (uint32_t)(26U - s_wave * 3U) : 10U;
        if ((s_tick % spawn_period) == 0U) {
            if (s_kills >= (uint16_t)(s_wave * 12U)) {
                spawn_enemy(2U);
            } else {
                uint8_t etype = ((rng_next() % 10U) < 3U) ? 1U : 0U;
                spawn_enemy(etype);
            }
        }
    }

    /* Update player bullets */
    for (int i = 0; i < MAX_PBULLETS; i++) {
        if (!s_pbul[i].active) continue;
        s_pbul[i].x += s_pbul[i].vx;
        s_pbul[i].y += s_pbul[i].vy;
        if (s_pbul[i].y < -8.0f || s_pbul[i].x < -4.0f || s_pbul[i].x > VIEW_W + 4.0f) {
            s_pbul[i].active = false;
        }
    }

    /* Update enemy bullets & player collision */
    for (int i = 0; i < MAX_EBULLETS; i++) {
        if (!s_ebul[i].active) continue;
        s_ebul[i].x += s_ebul[i].vx;
        s_ebul[i].y += s_ebul[i].vy;
        if (s_ebul[i].y > VIEW_H + 8.0f || s_ebul[i].x < -6.0f || s_ebul[i].x > VIEW_W + 6.0f) {
            s_ebul[i].active = false;
            continue;
        }
        if (fabsf(s_ebul[i].x - s_px) < 10.0f && fabsf(s_ebul[i].y - s_py) < 10.0f) {
            s_ebul[i].active = false;
            damage_player();
        }
    }

    /* Update enemies & collisions */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &s_enemies[i];
        if (!e->active) continue;

        if (e->type == 2U) {
            /* Boss motion & 3-way bullet fan */
            if (e->y < 36.0f) {
                e->y += e->vy;
            } else {
                e->x += e->vx;
                if (e->x < 34.0f || e->x > VIEW_W - 34.0f) {
                    e->vx = -e->vx;
                }
                if (e->fire_cd > 0U) {
                    e->fire_cd--;
                } else {
                    e->fire_cd = (s_wave < 5U) ? (uint8_t)(26U - s_wave * 3U) : 14U;
                    spawn_ebullet(e->x, e->y + 18.0f, 0.0f, 3.4f);
                    spawn_ebullet(e->x - 14.0f, e->y + 14.0f, -1.4f, 3.0f);
                    spawn_ebullet(e->x + 14.0f, e->y + 14.0f, 1.4f, 3.0f);
                }
            }
        } else {
            e->y += e->vy;
            if (e->type == 0U) {
                e->x += sinf((float)(s_tick + e->phase) * 0.12f) * 1.8f;
            } else {
                if (e->fire_cd > 0U) {
                    e->fire_cd--;
                } else {
                    e->fire_cd = 42U;
                    float dx = s_px - e->x;
                    float dy = s_py - e->y;
                    float d = sqrtf(dx * dx + dy * dy);
                    if (d > 1.0f) {
                        spawn_ebullet(e->x, e->y + 8.0f, (dx / d) * 3.0f, (dy / d) * 3.0f);
                    }
                }
            }
            if (e->x < 12.0f) e->x = 12.0f;
            if (e->x > VIEW_W - 12.0f) e->x = VIEW_W - 12.0f;
            if (e->y > VIEW_H + 16.0f) {
                e->active = false;
                continue;
            }
        }

        float hit_rx = (e->type == 2U) ? 26.0f : 11.0f;
        float hit_ry = (e->type == 2U) ? 16.0f : 10.0f;

        /* Check player bullet hits */
        for (int b = 0; b < MAX_PBULLETS; b++) {
            if (!s_pbul[b].active) continue;
            if (fabsf(s_pbul[b].x - e->x) < hit_rx && fabsf(s_pbul[b].y - e->y) < hit_ry) {
                s_pbul[b].active = false;
                e->hp--;
                spawn_sparks(s_pbul[b].x, s_pbul[b].y, 3U, 1U);
                if (e->hp <= 0) {
                    e->active = false;
                    s_kills++;
                    if (e->type == 2U) {
                        s_boss_alive = false;
                        s_wave++;
                        spawn_sparks(e->x, e->y, 24U, 0U);
                        spawn_drop(e->x, e->y);
                        add_score(250U);
                    } else {
                        spawn_sparks(e->x, e->y, 10U, (e->type == 1U) ? 1U : 0U);
                        if ((rng_next() % 100U) < 18U) {
                            spawn_drop(e->x, e->y);
                        }
                        add_score((e->type == 1U) ? 30U : 15U);
                    }
                    break;
                }
            }
        }

        /* Check direct ship collision */
        if (e->active &&
            fabsf(e->x - s_px) < (hit_rx + 6.0f) &&
            fabsf(e->y - s_py) < (hit_ry + 6.0f)) {
            if (e->type != 2U) e->active = false;
            damage_player();
        }
    }

    /* Update powerup drops */
    for (int i = 0; i < MAX_DROPS; i++) {
        if (!s_drops[i].active) continue;
        s_drops[i].y += 1.8f;
        if (s_drops[i].y > VIEW_H + 10.0f) {
            s_drops[i].active = false;
            continue;
        }
        if (fabsf(s_drops[i].x - s_px) < 16.0f && fabsf(s_drops[i].y - s_py) < 16.0f) {
            s_drops[i].active = false;
            if (s_drops[i].kind == 0U) {
                if (s_weapon < 3U) {
                    s_weapon++;
                } else {
                    add_score(60U);
                }
            } else {
                s_shield = true;
            }
            spawn_sparks(s_px, s_py, 8U, 2U);
            update_hud();
        }
    }

    /* Update explosion sparks */
    for (int i = 0; i < MAX_SPARKS; i++) {
        if (s_sparks[i].life == 0U) continue;
        s_sparks[i].x += s_sparks[i].vx;
        s_sparks[i].y += s_sparks[i].vy;
        s_sparks[i].vx *= 0.94f;
        s_sparks[i].vy *= 0.94f;
        s_sparks[i].life--;
    }
}

static void render_strip(const gfx_strip_t *s, void *user_data)
{
    (void)user_data;

    /* Deep space background */
    gfx_clear(s, gfx_rgb(4, 7, 18));

    /* Stars */
    static const uint8_t star_br[4] = {80, 120, 180, 240};
    for (int i = 0; i < MAX_STARS; i++) {
        uint8_t br = star_br[s_stars[i].spd];
        uint16_t sc = (s_stars[i].spd == 3U) ? gfx_rgb(br, br, 255) : gfx_rgb(br / 2, br, br);
        gfx_put_px(s, s_stars[i].x, s_stars[i].y, sc);
        if (s_stars[i].spd == 3U) {
            gfx_put_px(s, s_stars[i].x, (int16_t)(s_stars[i].y + 1), sc);
        }
    }

    /* Powerups */
    for (int i = 0; i < MAX_DROPS; i++) {
        if (!s_drops[i].active) continue;
        int16_t dx = (int16_t)s_drops[i].x;
        int16_t dy = (int16_t)s_drops[i].y;
        uint16_t outer = (s_drops[i].kind == 0U) ? gfx_rgb(250, 204, 21) : gfx_rgb(16, 185, 129);
        gfx_fill_circle(s, dx, dy, 6, outer);
        gfx_fill_circle(s, dx, dy, 3, gfx_rgb(255, 255, 255));
    }

    /* Player bullets (neon cyan plasma) */
    uint16_t pbul_c = gfx_rgb(56, 238, 255);
    uint16_t pbul_core = gfx_rgb(240, 253, 255);
    for (int i = 0; i < MAX_PBULLETS; i++) {
        if (!s_pbul[i].active) continue;
        int16_t bx = (int16_t)s_pbul[i].x;
        int16_t by = (int16_t)s_pbul[i].y;
        gfx_fill_rect(s, (int16_t)(bx - 1), (int16_t)(by - 4), 3, 8, pbul_c);
        gfx_vline(s, bx, (int16_t)(by - 3), 6, pbul_core);
    }

    /* Enemy bullets (glowing crimson orbs) */
    for (int i = 0; i < MAX_EBULLETS; i++) {
        if (!s_ebul[i].active) continue;
        int16_t bx = (int16_t)s_ebul[i].x;
        int16_t by = (int16_t)s_ebul[i].y;
        gfx_fill_circle(s, bx, by, 3, gfx_rgb(244, 63, 94));
        gfx_put_px(s, bx, by, gfx_rgb(255, 228, 230));
    }

    /* Enemies */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        const enemy_t *e = &s_enemies[i];
        if (!e->active) continue;
        int16_t ex = (int16_t)e->x;
        int16_t ey = (int16_t)e->y;

        if (e->type == 2U) {
            /* Dreadnought Boss */
            gfx_fill_rect(s, (int16_t)(ex - 26), (int16_t)(ey - 10), 52, 16, gfx_rgb(159, 18, 57));
            gfx_fill_rect(s, (int16_t)(ex - 16), (int16_t)(ey - 14), 32, 24, gfx_rgb(225, 29, 72));
            gfx_fill_rect(s, (int16_t)(ex - 6),  (int16_t)(ey - 6),  12, 12, gfx_rgb(251, 191, 36));
            gfx_fill_rect(s, (int16_t)(ex - 22), (int16_t)(ey + 6),  6,  8,  gfx_rgb(244, 63, 94));
            gfx_fill_rect(s, (int16_t)(ex + 16), (int16_t)(ey + 6),  6,  8,  gfx_rgb(244, 63, 94));

            /* Boss HP bar */
            int16_t bar_w = (int16_t)((e->hp * 48) / e->max_hp);
            gfx_fill_rect(s, (int16_t)(ex - 24), (int16_t)(ey - 20), 48, 4, gfx_rgb(51, 65, 85));
            gfx_fill_rect(s, (int16_t)(ex - 24), (int16_t)(ey - 20), bar_w, 4, gfx_rgb(250, 204, 21));
        } else if (e->type == 1U) {
            /* Amber Striker */
            gfx_fill_rect(s, (int16_t)(ex - 10), (int16_t)(ey - 6), 20, 8, gfx_rgb(217, 119, 6));
            gfx_fill_rect(s, (int16_t)(ex - 5),  (int16_t)(ey - 8), 10, 14, gfx_rgb(251, 191, 36));
            gfx_fill_rect(s, (int16_t)(ex - 2),  (int16_t)(ey + 2), 4, 4, gfx_rgb(255, 255, 255));
        } else {
            /* Rose Scout */
            gfx_fill_rect(s, (int16_t)(ex - 8), (int16_t)(ey - 4), 16, 6, gfx_rgb(244, 63, 94));
            gfx_fill_rect(s, (int16_t)(ex - 3), (int16_t)(ey - 7), 6, 13, gfx_rgb(253, 164, 175));
        }
    }

    /* Player Starfighter (blink while invulnerable) */
    if (!s_game_over && ((s_invuln & 2U) == 0U)) {
        int16_t px = (int16_t)s_px;
        int16_t py = (int16_t)s_py;

        /* Shield halo */
        if (s_shield) {
            gfx_draw_rect(s, (int16_t)(px - 15), (int16_t)(py - 14), 30, 28, gfx_rgb(52, 211, 153));
        }

        /* Wings & fuselage */
        gfx_fill_rect(s, (int16_t)(px - 12), (int16_t)(py + 1),  24, 6,  gfx_rgb(6, 182, 212));
        gfx_fill_rect(s, (int16_t)(px - 6),  (int16_t)(py - 4),  12, 12, gfx_rgb(56, 189, 248));
        gfx_fill_rect(s, (int16_t)(px - 3),  (int16_t)(py - 11), 6,  18, gfx_rgb(240, 249, 255));
        gfx_fill_rect(s, (int16_t)(px - 1),  (int16_t)(py - 6),  2,  6,  gfx_rgb(14, 165, 233));

        /* Flickering engine thruster */
        int16_t fl = (int16_t)(4 + (s_tick & 3U));
        gfx_fill_rect(s, (int16_t)(px - 2), (int16_t)(py + 8), 4, fl, gfx_rgb(251, 146, 60));
    }

    /* Explosion sparks */
    for (int i = 0; i < MAX_SPARKS; i++) {
        if (s_sparks[i].life == 0U) continue;
        uint16_t shade = (uint16_t)(s_sparks[i].life * 14U);
        if (shade > 255U) shade = 255U;
        uint16_t c;
        if (s_sparks[i].color_id == 2U)      c = gfx_rgb_shaded(52, 211, 153, shade);
        else if (s_sparks[i].color_id == 1U) c = gfx_rgb_shaded(251, 191, 36, shade);
        else                                 c = gfx_rgb_shaded(251, 113, 133, shade);

        int16_t sx = (int16_t)s_sparks[i].x;
        int16_t sy = (int16_t)s_sparks[i].y;
        gfx_fill_rect(s, sx, sy, 2, 2, c);
    }
}

static void tick_cb(lv_timer_t *t)
{
    (void)t;
    if (s_paused || s_game_over) {
        return;
    }

    step_game();
    if (!s_game_over) {
        app_gfx_render(render_strip, NULL);
    }
}

static void field_touch_cb(lv_event_t *e)
{
    (void)e;
    if (s_paused || s_game_over) return;

    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL) return;

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    float tx = (float)(pt.x - VIEW_X);
    float ty = (float)(pt.y - VIEW_Y) - 22.0f; /* Slight upward offset so finger doesn't hide jet */

    if (tx < 14.0f) tx = 14.0f;
    if (tx > VIEW_W - 14.0f) tx = VIEW_W - 14.0f;
    if (ty < 24.0f) ty = 24.0f;
    if (ty > VIEW_H - 14.0f) ty = VIEW_H - 14.0f;

    /* Smooth high-responsiveness follow */
    s_px += (tx - s_px) * 0.65f;
    s_py += (ty - s_py) * 0.65f;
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

void app_game_shooter_open(void)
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
    lv_obj_set_style_text_color(s_hdr_lbl, lv_color_hex(0xFB7185), 0);
    lv_obj_center(s_hdr_lbl);

    lv_obj_t *pbtn = lv_button_create(hdr);
    lv_obj_set_size(pbtn, 50, 24);
    lv_obj_align(pbtn, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(pbtn, lv_color_hex(0xE11D48), 0);
    lv_obj_set_style_radius(pbtn, 6, 0);
    lv_obj_set_style_shadow_width(pbtn, 0, 0);
    lv_obj_add_event_cb(pbtn, pause_btn_cb, LV_EVENT_CLICKED, NULL);
    s_pause_lbl = lv_label_create(pbtn);
    lv_label_set_text(s_pause_lbl, "Pause");
    lv_obj_set_style_text_font(s_pause_lbl, &lv_font_montserrat_12, 0);
    lv_obj_center(s_pause_lbl);

    /* Sub-status strip */
    s_best_lbl = lv_label_create(scr);
    lv_obj_set_pos(s_best_lbl, 8, 37);
    lv_obj_set_style_text_font(s_best_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_best_lbl, lv_color_hex(0x94A3B8), 0);

    s_hp_lbl = lv_label_create(scr);
    lv_obj_align(s_hp_lbl, LV_ALIGN_TOP_RIGHT, -8, 37);
    lv_obj_set_style_text_font(s_hp_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_hp_lbl, lv_color_hex(0xF87171), 0);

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
    lv_obj_add_event_cb(frame, field_touch_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(frame, field_touch_cb, LV_EVENT_PRESSING, NULL);

    /* Bottom hint */
    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "Drag to fly  |  Yellow=Gun  Green=Shield");
    lv_obj_set_style_text_font(hint, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(hint, lv_color_hex(0x64748B), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -4);

    /* Game Over Overlay */
    s_overlay = lv_obj_create(frame);
    lv_obj_set_size(s_overlay, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(s_overlay, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_90, 0);
    lv_obj_set_style_border_width(s_overlay, 0, 0);
    lv_obj_remove_flag(s_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *ot = lv_label_create(s_overlay);
    lv_label_set_text(ot, "MISSION FAILED");
    lv_obj_set_style_text_font(ot, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(ot, lv_color_hex(0xFB7185), 0);
    lv_obj_align(ot, LV_ALIGN_CENTER, 0, -28);

    s_overlay_sub = lv_label_create(s_overlay);
    lv_obj_set_style_text_font(s_overlay_sub, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_overlay_sub, lv_color_hex(0xE2E8F0), 0);
    lv_obj_align(s_overlay_sub, LV_ALIGN_CENTER, 0, 4);

    lv_obj_t *again = lv_button_create(s_overlay);
    lv_obj_set_size(again, 114, 34);
    lv_obj_align(again, LV_ALIGN_CENTER, 0, 44);
    lv_obj_set_style_bg_color(again, lv_color_hex(0xF43F5E), 0);
    lv_obj_set_style_radius(again, 8, 0);
    lv_obj_add_event_cb(again, again_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *al = lv_label_create(again);
    lv_label_set_text(al, "Sortie Again");
    lv_obj_center(al);

    app_gfx_init(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, STRIP_H);
    reset_game();
    s_timer = lv_timer_create(tick_cb, 30, NULL);
}

void app_game_shooter_close(void)
{
    if (s_timer != NULL) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    app_gfx_deinit();
    s_hdr_lbl = NULL;
    s_best_lbl = NULL;
    s_hp_lbl = NULL;
    s_pause_lbl = NULL;
    s_overlay = NULL;
    s_overlay_sub = NULL;
}

#else

void app_game_shooter_open(void) {}
void app_game_shooter_close(void) {}

#endif
