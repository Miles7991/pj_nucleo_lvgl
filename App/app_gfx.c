#include "app_gfx.h"
#include "DEV_Config.h"
#include "st7789.h"
#include "lvgl.h"
#include <stdlib.h>

static uint16_t *s_strip_buf[2] = {NULL, NULL};
static uint16_t  s_vx = 0;
static uint16_t  s_vy = 0;
static uint16_t  s_vw = 0;
static uint16_t  s_vh = 0;
static uint16_t  s_sh = 0;

bool app_gfx_init(uint16_t vx, uint16_t vy, uint16_t vw, uint16_t vh, uint16_t strip_h)
{
    app_gfx_deinit();

    uint32_t bytes = (uint32_t)vw * strip_h * sizeof(uint16_t);
    s_strip_buf[0] = (uint16_t *)lv_malloc(bytes);
    if (s_strip_buf[0] == NULL) {
        return false;
    }
    s_strip_buf[1] = (uint16_t *)lv_malloc(bytes);
    /* Single-buffer fallback still works if LVGL heap is tight */

    s_vx = vx;
    s_vy = vy;
    s_vw = vw;
    s_vh = vh;
    s_sh = strip_h;
    return true;
}

void app_gfx_deinit(void)
{
    if (s_strip_buf[0] != NULL) {
        lv_free(s_strip_buf[0]);
        s_strip_buf[0] = NULL;
    }
    if (s_strip_buf[1] != NULL) {
        lv_free(s_strip_buf[1]);
        s_strip_buf[1] = NULL;
    }
    s_vw = 0;
    s_vh = 0;
}

void app_gfx_render(gfx_strip_render_cb_t cb, void *user_data)
{
    if (s_strip_buf[0] == NULL || cb == NULL || s_vw == 0U || s_vh == 0U) {
        return;
    }

    bool double_buf = (s_strip_buf[1] != NULL);
    uint8_t idx = 0U;
    bool dma_pending = false;

    for (uint16_t y = 0U; y < s_vh; y = (uint16_t)(y + s_sh)) {
        uint16_t cur_h = ((uint16_t)(s_vh - y) < s_sh) ? (uint16_t)(s_vh - y) : s_sh;

        if (!double_buf && dma_pending) {
            DEV_SPI_WaitUserDmaDone();
            dma_pending = false;
        }

        gfx_strip_t strip;
        strip.buf = s_strip_buf[idx];
        strip.w = (int16_t)s_vw;
        strip.h = (int16_t)s_vh;
        strip.y0 = (int16_t)y;
        strip.sh = (int16_t)cur_h;

        /* Render on Cortex-M4F while previous strip streams out via SPI2 DMA */
        cb(&strip, user_data);

        if (dma_pending) {
            DEV_SPI_WaitUserDmaDone();
            dma_pending = false;
        }

        dma_pending = st7789_flush_user_async(s_vx, (uint16_t)(s_vy + y),
                                              (uint16_t)(s_vx + s_vw - 1U),
                                              (uint16_t)(s_vy + y + cur_h - 1U),
                                              strip.buf);

        if (double_buf) {
            idx ^= 1U;
        }
    }

    if (dma_pending) {
        DEV_SPI_WaitUserDmaDone();
    }
}

void gfx_clear(const gfx_strip_t *s, uint16_t color)
{
    uint32_t total = (uint32_t)s->w * (uint32_t)s->sh;
    uint32_t pair = ((uint32_t)color << 16) | color;
    uint32_t *dst32 = (uint32_t *)s->buf;
    uint32_t pairs = total >> 1;

    while (pairs--) {
        *dst32++ = pair;
    }
    if (total & 1U) {
        s->buf[total - 1U] = color;
    }
}

void gfx_fill_rect(const gfx_strip_t *s, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
    int16_t x1 = x;
    int16_t y1 = y;
    int16_t x2 = (int16_t)(x + w - 1);
    int16_t y2 = (int16_t)(y + h - 1);

    int16_t sy2 = (int16_t)(s->y0 + s->sh - 1);
    if (x2 < 0 || x1 >= s->w || y2 < s->y0 || y1 > sy2) {
        return;
    }

    if (x1 < 0) x1 = 0;
    if (x2 >= s->w) x2 = (int16_t)(s->w - 1);
    if (y1 < s->y0) y1 = s->y0;
    if (y2 > sy2) y2 = sy2;

    int16_t cw = (int16_t)(x2 - x1 + 1);
    for (int16_t py = y1; py <= y2; py++) {
        uint16_t *row = &s->buf[(py - s->y0) * s->w + x1];
        for (int16_t i = 0; i < cw; i++) {
            row[i] = color;
        }
    }
}

void gfx_draw_rect(const gfx_strip_t *s, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color)
{
    gfx_hline(s, x, y, w, color);
    gfx_hline(s, x, (int16_t)(y + h - 1), w, color);
    gfx_vline(s, x, y, h, color);
    gfx_vline(s, (int16_t)(x + w - 1), y, h, color);
}

void gfx_hline(const gfx_strip_t *s, int16_t x, int16_t y, int16_t len, uint16_t color)
{
    int16_t ly = (int16_t)(y - s->y0);
    if (ly < 0 || ly >= s->sh || len <= 0) {
        return;
    }
    int16_t x1 = (x < 0) ? 0 : x;
    int16_t x2 = (int16_t)(x + len - 1);
    if (x2 >= s->w) x2 = (int16_t)(s->w - 1);
    if (x1 > x2) return;

    uint16_t *row = &s->buf[ly * s->w + x1];
    for (int16_t i = x1; i <= x2; i++) {
        *row++ = color;
    }
}

void gfx_vline(const gfx_strip_t *s, int16_t x, int16_t y, int16_t len, uint16_t color)
{
    if (x < 0 || x >= s->w || len <= 0) {
        return;
    }
    int16_t y1 = y;
    int16_t y2 = (int16_t)(y + len - 1);
    int16_t sy2 = (int16_t)(s->y0 + s->sh - 1);
    if (y2 < s->y0 || y1 > sy2) return;
    if (y1 < s->y0) y1 = s->y0;
    if (y2 > sy2) y2 = sy2;

    uint16_t *p = &s->buf[(y1 - s->y0) * s->w + x];
    for (int16_t py = y1; py <= y2; py++) {
        *p = color;
        p += s->w;
    }
}

void gfx_draw_line(const gfx_strip_t *s, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color)
{
    int16_t sy2 = (int16_t)(s->y0 + s->sh - 1);
    int16_t min_y = (y0 < y1) ? y0 : y1;
    int16_t max_y = (y0 > y1) ? y0 : y1;
    if (max_y < s->y0 || min_y > sy2) {
        return;
    }

    int16_t dx = (int16_t)abs(x1 - x0);
    int16_t sx = (x0 < x1) ? 1 : -1;
    int16_t dy = (int16_t)-abs(y1 - y0);
    int16_t sy = (y0 < y1) ? 1 : -1;
    int16_t err = (int16_t)(dx + dy);

    for (;;) {
        int16_t ly = (int16_t)(y0 - s->y0);
        if (x0 >= 0 && x0 < s->w && ly >= 0 && ly < s->sh) {
            s->buf[ly * s->w + x0] = color;
        }
        if (x0 == x1 && y0 == y1) break;
        int16_t e2 = (int16_t)(err * 2);
        if (e2 >= dy) {
            err = (int16_t)(err + dy);
            x0 = (int16_t)(x0 + sx);
        }
        if (e2 <= dx) {
            err = (int16_t)(err + dx);
            y0 = (int16_t)(y0 + sy);
        }
    }
}

void gfx_fill_circle(const gfx_strip_t *s, int16_t cx, int16_t cy, int16_t r, uint16_t color)
{
    int16_t sy2 = (int16_t)(s->y0 + s->sh - 1);
    if ((cy + r) < s->y0 || (cy - r) > sy2 || (cx + r) < 0 || (cx - r) >= s->w) {
        return;
    }

    int16_t y1 = (int16_t)(cy - r);
    int16_t y2 = (int16_t)(cy + r);
    if (y1 < s->y0) y1 = s->y0;
    if (y2 > sy2) y2 = sy2;

    int32_t r2 = (int32_t)r * r;
    for (int16_t py = y1; py <= y2; py++) {
        int32_t dy = py - cy;
        int32_t dy2 = dy * dy;
        int16_t span = 0;
        while (((int32_t)(span + 1) * (span + 1) + dy2) <= r2) {
            span++;
        }
        gfx_hline(s, (int16_t)(cx - span), py, (int16_t)(span * 2 + 1), color);
    }
}
