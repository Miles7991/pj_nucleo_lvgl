#ifndef APP_GFX_H
#define APP_GFX_H

#include <stdbool.h>
#include <stdint.h>

/*
 * Lightweight strip-buffered RGB565 (byte-swapped for ST7789) rendering engine.
 * Allocates two small strip buffers temporarily via lv_malloc() when active,
 * pipelining Cortex-M4F CPU rendering with 21 MHz SPI2 DMA transmission.
 */
typedef struct {
    uint16_t *buf;      /* Current strip pixel buffer (RGB565 byte-swapped) */
    int16_t   w;        /* Viewport width */
    int16_t   h;        /* Full viewport height */
    int16_t   y0;       /* Top Y of current strip in viewport coords */
    int16_t   sh;       /* Height of current strip */
} gfx_strip_t;

typedef void (*gfx_strip_render_cb_t)(const gfx_strip_t *s, void *user_data);

bool app_gfx_init(uint16_t vx, uint16_t vy, uint16_t vw, uint16_t vh, uint16_t strip_h);
void app_gfx_deinit(void);
void app_gfx_render(gfx_strip_render_cb_t cb, void *user_data);

/* Convert 8-bit RGB to byte-swapped RGB565 ready for ST7789 DMA */
static inline uint16_t gfx_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    uint16_t c = (uint16_t)(((uint16_t)(r & 0xF8U) << 8) |
                            ((uint16_t)(g & 0xFCU) << 3) |
                            ((uint16_t)(b) >> 3));
    return (uint16_t)((c << 8) | (c >> 8));
}

/* Shade an RGB888 color by 0..255 intensity and return byte-swapped RGB565 */
static inline uint16_t gfx_rgb_shaded(uint8_t r, uint8_t g, uint8_t b, uint16_t shade)
{
    if (shade > 255U) shade = 255U;
    return gfx_rgb((uint8_t)((r * shade) >> 8),
                   (uint8_t)((g * shade) >> 8),
                   (uint8_t)((b * shade) >> 8));
}

static inline void gfx_put_px(const gfx_strip_t *s, int16_t x, int16_t y, uint16_t color)
{
    int16_t ly = (int16_t)(y - s->y0);
    if (x >= 0 && x < s->w && ly >= 0 && ly < s->sh) {
        s->buf[ly * s->w + x] = color;
    }
}

void gfx_clear(const gfx_strip_t *s, uint16_t color);
void gfx_fill_rect(const gfx_strip_t *s, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
void gfx_draw_rect(const gfx_strip_t *s, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color);
void gfx_hline(const gfx_strip_t *s, int16_t x, int16_t y, int16_t len, uint16_t color);
void gfx_vline(const gfx_strip_t *s, int16_t x, int16_t y, int16_t len, uint16_t color);
void gfx_draw_line(const gfx_strip_t *s, int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint16_t color);
void gfx_fill_circle(const gfx_strip_t *s, int16_t cx, int16_t cy, int16_t r, uint16_t color);

#endif /* APP_GFX_H */
