#include "lcd.h"
#include "DEV_Config.h"

#define LCD_DRAW_BUF_LINES   24U

static lv_display_t *lcd_disp = NULL;
static volatile bool disp_flush_enabled = true;

static void disp_flush(lv_display_t *disp_drv, const lv_area_t *area, uint8_t *px_map)
{
    if (!disp_flush_enabled) {
        lv_display_flush_ready(disp_drv);
        return;
    }

    /* Start asynchronous DMA transfer; LVGL waits via disp_flush_wait when needed */
    bool async_started = st7789_flush_async((uint16_t)area->x1, (uint16_t)area->y1,
                                            (uint16_t)area->x2, (uint16_t)area->y2,
                                            (const uint16_t *)px_map);
    if (!async_started) {
        lv_display_flush_ready(disp_drv);
    }
}

static void disp_flush_wait(lv_display_t *disp_drv)
{
    (void)disp_drv;
    DEV_SPI_WaitLcdDmaDone();
}

void lv_port_display_init(void)
{
    st7789_init();

    lcd_disp = lv_display_create(ST7789_WIDTH, ST7789_HEIGHT);
    lv_display_set_color_format(lcd_disp, LV_COLOR_FORMAT_RGB565_SWAPPED);
    lv_display_set_flush_cb(lcd_disp, disp_flush);
    lv_display_set_flush_wait_cb(lcd_disp, disp_flush_wait);
    lv_display_set_rotation(lcd_disp, LV_DISPLAY_ROTATION_0);

    /* Two partial draw buffers for true CPU+DMA double buffering */
    uint32_t buf_size = (uint32_t)ST7789_WIDTH * LCD_DRAW_BUF_LINES *
                        lv_color_format_get_size(lv_display_get_color_format(lcd_disp));

    uint8_t *buf1 = lv_malloc(buf_size);
    if (buf1 == NULL) {
        LV_LOG_ERROR("display draw buffer 1 malloc failed");
        return;
    }

    uint8_t *buf2 = lv_malloc(buf_size);
    if (buf2 == NULL) {
        LV_LOG_WARN("display draw buffer 2 malloc failed, falling back to single buffer");
    }

    lv_display_set_buffers(lcd_disp, buf1, buf2, buf_size, LV_DISPLAY_RENDER_MODE_PARTIAL);
}

lv_display_t *lv_port_get_display(void)
{
    return lcd_disp;
}
