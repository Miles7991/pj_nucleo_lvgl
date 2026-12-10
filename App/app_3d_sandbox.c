#include "app_3d_sandbox.h"
#include "app_config.h"

#if (APP_ACTIVE_MODE == APP_MODE_MINI_HUB)

#include "app_gfx.h"
#include "app_launcher.h"
#include "main.h"
#include "lvgl.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#define VIEW_X          8
#define VIEW_Y          40
#define VIEW_W          224
#define VIEW_H          208
#define STRIP_H         16

#define MAX_VERTS       64
#define MAX_EDGES       128
#define MAX_PARTICLES   72

typedef struct {
    float x, y, z;
} vec3_t;

typedef struct {
    int16_t sx, sy;
    float   z;
} proj_v_t;

typedef struct {
    uint8_t a, b;
    uint8_t group;  /* 0=primary, 1=accent inner mesh */
} edge_t;

typedef struct {
    float   x, y;
    float   px, py;
    float   vx, vy;
    uint8_t hue;
} particle_t;

static vec3_t      s_verts[MAX_VERTS];
static proj_v_t    s_proj[MAX_VERTS];
static edge_t      s_edges[MAX_EDGES];
static uint8_t     s_vcount = 0;
static uint8_t     s_ecount = 0;

static particle_t  s_parts[MAX_PARTICLES];

static uint8_t     s_mode = 0;          /* 0=3D Engine, 1=Particle Sandbox */
static uint8_t     s_shape = 0;         /* 0=HyperCube, 1=Icosahedron, 2=Torus */
static uint8_t     s_palette = 0;       /* 0=Cyan/Magenta, 1=Sunset, 2=Matrix */
static uint8_t     s_force_mode = 0;    /* 0=Vortex, 1=Gravity, 2=Repel */
static bool        s_auto_spin = true;

static float       s_rx = 0.45f;
static float       s_ry = 0.60f;
static float       s_vx_rot = 0.018f;
static float       s_vy_rot = 0.032f;

static bool        s_touching = false;
static int32_t     s_touch_x = VIEW_W / 2;
static int32_t     s_touch_y = VIEW_H / 2;
static int32_t     s_prev_tx = 0;
static int32_t     s_prev_ty = 0;
static uint32_t    s_frame = 0;

static lv_timer_t *s_timer = NULL;
static lv_obj_t   *s_hdr_lbl = NULL;
static lv_obj_t   *s_mode_btn_lbl = NULL;
static lv_obj_t   *s_btn1_lbl = NULL;
static lv_obj_t   *s_btn2_lbl = NULL;
static lv_obj_t   *s_btn3_lbl = NULL;
static lv_obj_t   *s_hint_lbl = NULL;

static uint32_t s_rng = 0x3D9A77F3U;
static uint32_t rng_next(void)
{
    s_rng ^= HAL_GetTick();
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

/* ==================== 3D MESH GENERATORS ==================== */

static void add_edge(uint8_t a, uint8_t b, uint8_t group)
{
    if (s_ecount < MAX_EDGES) {
        s_edges[s_ecount].a = a;
        s_edges[s_ecount].b = b;
        s_edges[s_ecount].group = group;
        s_ecount++;
    }
}

static void build_shape(uint8_t shape)
{
    s_vcount = 0;
    s_ecount = 0;

    if (shape == 0U) {
        /* Nested HyperCube: outer cube (0..7) + inner octahedron (8..13) */
        static const int8_t cv[8][3] = {
            {-1,-1,-1}, { 1,-1,-1}, { 1, 1,-1}, {-1, 1,-1},
            {-1,-1, 1}, { 1,-1, 1}, { 1, 1, 1}, {-1, 1, 1}
        };
        for (int i = 0; i < 8; i++) {
            s_verts[s_vcount++] = (vec3_t){cv[i][0] * 1.15f, cv[i][1] * 1.15f, cv[i][2] * 1.15f};
        }
        static const uint8_t ce[12][2] = {
            {0,1},{1,2},{2,3},{3,0},
            {4,5},{5,6},{6,7},{7,4},
            {0,4},{1,5},{2,6},{3,7}
        };
        for (int i = 0; i < 12; i++) add_edge(ce[i][0], ce[i][1], 0U);

        /* Inner octahedron */
        s_verts[s_vcount++] = (vec3_t){ 0.0f, -0.95f,  0.0f}; /* 8 */
        s_verts[s_vcount++] = (vec3_t){ 0.0f,  0.95f,  0.0f}; /* 9 */
        s_verts[s_vcount++] = (vec3_t){-0.95f, 0.0f,   0.0f}; /* 10 */
        s_verts[s_vcount++] = (vec3_t){ 0.95f, 0.0f,   0.0f}; /* 11 */
        s_verts[s_vcount++] = (vec3_t){ 0.0f,  0.0f,  -0.95f};/* 12 */
        s_verts[s_vcount++] = (vec3_t){ 0.0f,  0.0f,   0.95f};/* 13 */
        static const uint8_t oe[12][2] = {
            {8,10},{8,11},{8,12},{8,13},
            {9,10},{9,11},{9,12},{9,13},
            {10,12},{12,11},{11,13},{13,10}
        };
        for (int i = 0; i < 12; i++) add_edge(oe[i][0], oe[i][1], 1U);
    } else if (shape == 1U) {
        /* Geodesic Icosahedron (12 verts, 30 edges) */
        const float p = 1.618034f * 0.78f;
        const float q = 0.78f;
        const vec3_t iv[12] = {
            {-q,  p,  0}, { q,  p,  0}, {-q, -p,  0}, { q, -p,  0},
            { 0, -q,  p}, { 0,  q,  p}, { 0, -q, -p}, { 0,  q, -p},
            { p,  0, -q}, { p,  0,  q}, {-p,  0, -q}, {-p,  0,  q}
        };
        for (int i = 0; i < 12; i++) s_verts[s_vcount++] = iv[i];

        /* Connect all pairs whose squared distance is close to edge length (2*q)^2 */
        float max_d2 = (2.0f * q) * (2.0f * q) * 1.15f;
        for (uint8_t i = 0; i < 12; i++) {
            for (uint8_t j = (uint8_t)(i + 1); j < 12; j++) {
                float dx = s_verts[i].x - s_verts[j].x;
                float dy = s_verts[i].y - s_verts[j].y;
                float dz = s_verts[i].z - s_verts[j].z;
                if ((dx * dx + dy * dy + dz * dz) < max_d2) {
                    add_edge(i, j, (uint8_t)((i + j) & 1U));
                }
            }
        }
    } else {
        /* Parametric 3D Torus: 10 major rings x 6 minor segments = 60 verts, 120 edges */
        const int U = 10;
        const int V = 6;
        const float R = 1.12f;
        const float r = 0.44f;
        const float two_pi = 6.283185f;

        for (int i = 0; i < U; i++) {
            float u = two_pi * (float)i / (float)U;
            float cu = cosf(u), su = sinf(u);
            for (int j = 0; j < V; j++) {
                float v = two_pi * (float)j / (float)V;
                float cv = cosf(v), sv = sinf(v);
                float rad = R + r * cv;
                s_verts[s_vcount++] = (vec3_t){rad * cu, rad * su, r * sv};
            }
        }
        for (int i = 0; i < U; i++) {
            int ni = (i + 1) % U;
            for (int j = 0; j < V; j++) {
                int nj = (j + 1) % V;
                uint8_t cur = (uint8_t)(i * V + j);
                add_edge(cur, (uint8_t)(ni * V + j), 0U);
                add_edge(cur, (uint8_t)(i * V + nj), 1U);
            }
        }
    }
}

static void project_mesh(void)
{
    float cx = cosf(s_rx), sx = sinf(s_rx);
    float cy = cosf(s_ry), sy = sinf(s_ry);

    for (uint8_t i = 0; i < s_vcount; i++) {
        float x = s_verts[i].x;
        float y = s_verts[i].y;
        float z = s_verts[i].z;

        /* Rotate around Y */
        float x1 = x * cy + z * sy;
        float z1 = -x * sy + z * cy;
        /* Rotate around X */
        float y2 = y * cx - z1 * sx;
        float z2 = y * sx + z1 * cx;

        float denom = z2 + 4.3f;
        if (denom < 0.8f) denom = 0.8f;
        float scale = 175.0f / denom;

        s_proj[i].sx = (int16_t)(VIEW_W / 2 + (int16_t)(x1 * scale));
        s_proj[i].sy = (int16_t)(VIEW_H / 2 - 4 + (int16_t)(y2 * scale));
        s_proj[i].z = z2;
    }
}

static uint16_t palette_color(uint8_t group, uint16_t shade)
{
    if (s_palette == 0U) {
        /* Neon Cyan & Magenta */
        return (group == 0U) ? gfx_rgb_shaded(34, 211, 238, shade)
                             : gfx_rgb_shaded(232, 121, 249, shade);
    } else if (s_palette == 1U) {
        /* Cyber Sunset Gold & Rose */
        return (group == 0U) ? gfx_rgb_shaded(251, 191, 36, shade)
                             : gfx_rgb_shaded(251, 113, 133, shade);
    } else {
        /* Matrix Emerald & Lime */
        return (group == 0U) ? gfx_rgb_shaded(16, 185, 129, shade)
                             : gfx_rgb_shaded(163, 230, 53, shade);
    }
}

static void render_3d_strip(const gfx_strip_t *s, void *user_data)
{
    (void)user_data;

    gfx_clear(s, gfx_rgb(6, 10, 22));

    /* Subtle cyber horizon grid at bottom of viewport */
    if (s->y0 + s->sh > VIEW_H - 42) {
        uint16_t gc = gfx_rgb(20, 34, 62);
        for (int16_t gy = VIEW_H - 38; gy < VIEW_H; gy = (int16_t)(gy + 10)) {
            gfx_hline(s, 0, gy, VIEW_W, gc);
        }
        for (int16_t gx = -40; gx <= VIEW_W + 40; gx = (int16_t)(gx + 28)) {
            int16_t top_x = (int16_t)(VIEW_W / 2 + (gx - VIEW_W / 2) / 2);
            gfx_draw_line(s, top_x, (int16_t)(VIEW_H - 38), gx, (int16_t)(VIEW_H - 1), gc);
        }
    }

    /* Draw depth-shaded 3D edges */
    for (uint8_t i = 0; i < s_ecount; i++) {
        const proj_v_t *va = &s_proj[s_edges[i].a];
        const proj_v_t *vb = &s_proj[s_edges[i].b];
        float avg_z = (va->z + vb->z) * 0.5f;
        /* Front (z < 0) is brightest, back (z > 0) dims smoothly */
        int32_t shade = (int32_t)(180.0f - avg_z * 58.0f);
        if (shade < 48) shade = 48;
        if (shade > 255) shade = 255;

        uint16_t c = palette_color(s_edges[i].group, (uint16_t)shade);
        gfx_draw_line(s, va->sx, va->sy, vb->sx, vb->sy, c);
    }

    /* Glowing vertex nodes on Cube & Icosahedron */
    if (s_vcount <= 20U) {
        for (uint8_t i = 0; i < s_vcount; i++) {
            if (s_proj[i].z < 0.6f) {
                gfx_fill_rect(s, (int16_t)(s_proj[i].sx - 1), (int16_t)(s_proj[i].sy - 1),
                              3, 3, gfx_rgb(248, 250, 252));
            }
        }
    }
}

/* ==================== GRAVITY PARTICLE SANDBOX ==================== */

static void init_particles(bool burst_center)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        float ang = (float)(rng_next() % 360U) * 0.017453f;
        if (burst_center) {
            float spd = 1.2f + (float)(rng_next() % 45U) * 0.12f;
            s_parts[i].x = VIEW_W * 0.5f;
            s_parts[i].y = VIEW_H * 0.5f;
            s_parts[i].vx = cosf(ang) * spd;
            s_parts[i].vy = sinf(ang) * spd;
        } else {
            float rad = 20.0f + (float)(rng_next() % 65U);
            s_parts[i].x = VIEW_W * 0.5f + cosf(ang) * rad;
            s_parts[i].y = VIEW_H * 0.5f + sinf(ang) * rad;
            /* Orbital tangential velocity */
            s_parts[i].vx = -sinf(ang) * 2.4f;
            s_parts[i].vy =  cosf(ang) * 2.4f;
        }
        s_parts[i].px = s_parts[i].x;
        s_parts[i].py = s_parts[i].y;
        s_parts[i].hue = (uint8_t)(i % 5);
    }
}

static void step_particles(void)
{
    float ax_pt = s_touching ? (float)s_touch_x : (VIEW_W * 0.5f);
    float ay_pt = s_touching ? (float)s_touch_y : (VIEW_H * 0.5f);

    for (int i = 0; i < MAX_PARTICLES; i++) {
        particle_t *p = &s_parts[i];
        p->px = p->x;
        p->py = p->y;

        float dx = ax_pt - p->x;
        float dy = ay_pt - p->y;
        float d2 = dx * dx + dy * dy + 28.0f;
        float inv_d = 1.0f / sqrtf(d2);
        float nx = dx * inv_d;
        float ny = dy * inv_d;

        if (s_touching) {
            if (s_force_mode == 0U) {
                /* Vortex swirl */
                float pull = 90.0f / d2;
                p->vx += nx * pull - ny * 0.42f;
                p->vy += ny * pull + nx * 0.42f;
            } else if (s_force_mode == 1U) {
                /* Strong black-hole gravity */
                float pull = 160.0f / d2;
                p->vx += nx * pull;
                p->vy += ny * pull;
            } else {
                /* Shockwave repel */
                float push = 180.0f / d2;
                p->vx -= nx * push;
                p->vy -= ny * push;
            }
        } else {
            /* Gentle ambient orbit around screen center */
            float pull = 24.0f / d2;
            p->vx += nx * pull - ny * 0.04f;
            p->vy += ny * pull + nx * 0.04f;
        }

        /* Velocity damping & clamp */
        p->vx *= 0.985f;
        p->vy *= 0.985f;
        if (p->vx > 7.5f)  p->vx = 7.5f;
        if (p->vx < -7.5f) p->vx = -7.5f;
        if (p->vy > 7.5f)  p->vy = 7.5f;
        if (p->vy < -7.5f) p->vy = -7.5f;

        p->x += p->vx;
        p->y += p->vy;

        /* Elastic wall bounce */
        if (p->x < 2.0f) { p->x = 2.0f; p->vx = -p->vx * 0.85f; }
        else if (p->x > VIEW_W - 3.0f) { p->x = VIEW_W - 3.0f; p->vx = -p->vx * 0.85f; }
        if (p->y < 2.0f) { p->y = 2.0f; p->vy = -p->vy * 0.85f; }
        else if (p->y > VIEW_H - 3.0f) { p->y = VIEW_H - 3.0f; p->vy = -p->vy * 0.85f; }
    }
}

static void render_particles_strip(const gfx_strip_t *s, void *user_data)
{
    (void)user_data;

    static const uint8_t hues[5][3] = {
        { 56, 189, 248}, /* Cyan */
        {232, 121, 249}, /* Magenta */
        {250, 204,  21}, /* Gold */
        { 52, 211, 153}, /* Emerald */
        {251, 113, 133}, /* Rose */
    };

    gfx_clear(s, gfx_rgb(4, 6, 16));

    /* Touch Singularity Halo */
    if (s_touching) {
        int16_t r = (int16_t)(10 + ((s_frame >> 1) & 3U));
        uint16_t ring_c = (s_force_mode == 2U) ? gfx_rgb(244, 63, 94) : gfx_rgb(168, 85, 247);
        gfx_draw_rect(s, (int16_t)(s_touch_x - r), (int16_t)(s_touch_y - r),
                      (int16_t)(r * 2), (int16_t)(r * 2), ring_c);
        gfx_fill_circle(s, (int16_t)s_touch_x, (int16_t)s_touch_y, 3, gfx_rgb(255, 255, 255));
    }

    for (int i = 0; i < MAX_PARTICLES; i++) {
        const particle_t *p = &s_parts[i];
        const uint8_t *rgb = hues[p->hue];
        uint16_t tail_c = gfx_rgb_shaded(rgb[0], rgb[1], rgb[2], 130U);
        uint16_t head_c = gfx_rgb(rgb[0], rgb[1], rgb[2]);

        int16_t x0 = (int16_t)p->px;
        int16_t y0 = (int16_t)p->py;
        int16_t x1 = (int16_t)p->x;
        int16_t y1 = (int16_t)p->y;

        gfx_draw_line(s, x0, y0, x1, y1, tail_c);
        gfx_fill_rect(s, (int16_t)(x1 - 1), (int16_t)(y1 - 1), 2, 2, head_c);
    }
}

/* ==================== UI & EVENTS ==================== */

static void update_labels(void)
{
    if (s_mode == 0U) {
        static const char *shape_names[3] = {"Cube", "Icosa", "Torus"};
        static const char *pal_names[3] = {"Neon", "Sun", "Mtrx"};
        if (s_hdr_lbl)      lv_label_set_text(s_hdr_lbl, "3D ENGINE");
        if (s_mode_btn_lbl) lv_label_set_text(s_mode_btn_lbl, "FX >");
        if (s_btn1_lbl)     lv_label_set_text(s_btn1_lbl, shape_names[s_shape]);
        if (s_btn2_lbl)     lv_label_set_text(s_btn2_lbl, s_auto_spin ? "Spin:ON" : "Spin:OFF");
        if (s_btn3_lbl)     lv_label_set_text(s_btn3_lbl, pal_names[s_palette]);
        if (s_hint_lbl)     lv_label_set_text(s_hint_lbl, "Drag 3D mesh to rotate with inertia");
    } else {
        static const char *force_names[3] = {"Vortex", "Gravity", "Repel"};
        if (s_hdr_lbl)      lv_label_set_text(s_hdr_lbl, "PARTICLE FX");
        if (s_mode_btn_lbl) lv_label_set_text(s_mode_btn_lbl, "3D >");
        if (s_btn1_lbl)     lv_label_set_text(s_btn1_lbl, force_names[s_force_mode]);
        if (s_btn2_lbl)     lv_label_set_text(s_btn2_lbl, "Burst!");
        if (s_btn3_lbl)     lv_label_set_text(s_btn3_lbl, "Orbit");
        if (s_hint_lbl)     lv_label_set_text(s_hint_lbl, "Touch & hold viewport to warp particles");
    }
}

static void tick_cb(lv_timer_t *t)
{
    (void)t;
    s_frame++;

    if (s_mode == 0U) {
        if (!s_touching) {
            if (s_auto_spin) {
                s_rx += s_vx_rot;
                s_ry += s_vy_rot;
                /* Smoothly relax momentum back toward gentle cruise speed */
                s_vx_rot = s_vx_rot * 0.96f + 0.015f * 0.04f;
                s_vy_rot = s_vy_rot * 0.96f + 0.028f * 0.04f;
            } else {
                s_rx += s_vx_rot;
                s_ry += s_vy_rot;
                s_vx_rot *= 0.92f;
                s_vy_rot *= 0.92f;
            }
        }
        project_mesh();
        app_gfx_render(render_3d_strip, NULL);
    } else {
        step_particles();
        app_gfx_render(render_particles_strip, NULL);
    }
}

static void view_touch_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_indev_t *indev = lv_indev_active();
    if (indev == NULL) return;

    lv_point_t pt;
    lv_indev_get_point(indev, &pt);

    int32_t lx = pt.x - VIEW_X;
    int32_t ly = pt.y - VIEW_Y;
    if (lx < 0) lx = 0;
    if (lx >= VIEW_W) lx = VIEW_W - 1;
    if (ly < 0) ly = 0;
    if (ly >= VIEW_H) ly = VIEW_H - 1;

    if (code == LV_EVENT_PRESSED) {
        s_touching = true;
        s_touch_x = lx;
        s_touch_y = ly;
        s_prev_tx = lx;
        s_prev_ty = ly;
    } else if (code == LV_EVENT_PRESSING && s_touching) {
        int32_t dx = lx - s_prev_tx;
        int32_t dy = ly - s_prev_ty;
        s_prev_tx = lx;
        s_prev_ty = ly;
        s_touch_x = lx;
        s_touch_y = ly;

        if (s_mode == 0U) {
            s_vy_rot = (float)dx * 0.022f;
            s_vx_rot = (float)dy * 0.022f;
            s_ry += s_vy_rot;
            s_rx += s_vx_rot;
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        s_touching = false;
    }
}

static void mode_btn_cb(lv_event_t *e)
{
    (void)e;
    s_mode ^= 1U;
    s_touching = false;
    update_labels();
}

static void btn1_cb(lv_event_t *e)
{
    (void)e;
    if (s_mode == 0U) {
        s_shape = (uint8_t)((s_shape + 1U) % 3U);
        build_shape(s_shape);
    } else {
        s_force_mode = (uint8_t)((s_force_mode + 1U) % 3U);
    }
    update_labels();
}

static void btn2_cb(lv_event_t *e)
{
    (void)e;
    if (s_mode == 0U) {
        s_auto_spin = !s_auto_spin;
    } else {
        init_particles(true);
    }
    update_labels();
}

static void btn3_cb(lv_event_t *e)
{
    (void)e;
    if (s_mode == 0U) {
        s_palette = (uint8_t)((s_palette + 1U) % 3U);
    } else {
        init_particles(false);
    }
    update_labels();
}

static void back_btn_cb(lv_event_t *e)
{
    (void)e;
    app_launcher_show_home();
}

static lv_obj_t *make_bar_btn(lv_obj_t *parent, int32_t x, int32_t y, int32_t w,
                              uint32_t bg_hex, lv_event_cb_t cb, lv_obj_t **out_lbl)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_size(b, w, 34);
    lv_obj_set_style_bg_color(b, lv_color_hex(bg_hex), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x9333EA), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(b, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *l = lv_label_create(b);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
    lv_obj_center(l);
    if (out_lbl) *out_lbl = l;
    return b;
}

void app_3d_sandbox_open(void)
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
    lv_obj_set_style_text_color(s_hdr_lbl, lv_color_hex(0xC084FC), 0);
    lv_obj_center(s_hdr_lbl);

    lv_obj_t *mbtn = lv_button_create(hdr);
    lv_obj_set_size(mbtn, 50, 24);
    lv_obj_align(mbtn, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(mbtn, lv_color_hex(0x7C3AED), 0);
    lv_obj_set_style_radius(mbtn, 6, 0);
    lv_obj_set_style_shadow_width(mbtn, 0, 0);
    lv_obj_add_event_cb(mbtn, mode_btn_cb, LV_EVENT_CLICKED, NULL);
    s_mode_btn_lbl = lv_label_create(mbtn);
    lv_obj_set_style_text_font(s_mode_btn_lbl, &lv_font_montserrat_12, 0);
    lv_obj_center(s_mode_btn_lbl);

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

    /* Bottom Action Buttons */
    make_bar_btn(scr, 8,   258, 70, 0x1E293B, btn1_cb, &s_btn1_lbl);
    make_bar_btn(scr, 85,  258, 70, 0x1E293B, btn2_cb, &s_btn2_lbl);
    make_bar_btn(scr, 162, 258, 70, 0x1E293B, btn3_cb, &s_btn3_lbl);

    s_hint_lbl = lv_label_create(scr);
    lv_obj_set_style_text_font(s_hint_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_hint_lbl, lv_color_hex(0x64748B), 0);
    lv_obj_align(s_hint_lbl, LV_ALIGN_BOTTOM_MID, 0, -6);

    s_mode = 0U;
    s_shape = 0U;
    s_palette = 0U;
    s_force_mode = 0U;
    s_auto_spin = true;
    s_touching = false;
    s_frame = 0;

    build_shape(s_shape);
    init_particles(false);
    update_labels();

    app_gfx_init(VIEW_X, VIEW_Y, VIEW_W, VIEW_H, STRIP_H);
    s_timer = lv_timer_create(tick_cb, 30, NULL);
}

void app_3d_sandbox_close(void)
{
    if (s_timer != NULL) {
        lv_timer_delete(s_timer);
        s_timer = NULL;
    }
    app_gfx_deinit();
    s_touching = false;
    s_hdr_lbl = NULL;
    s_mode_btn_lbl = NULL;
    s_btn1_lbl = NULL;
    s_btn2_lbl = NULL;
    s_btn3_lbl = NULL;
    s_hint_lbl = NULL;
}

#else

void app_3d_sandbox_open(void) {}
void app_3d_sandbox_close(void) {}

#endif
