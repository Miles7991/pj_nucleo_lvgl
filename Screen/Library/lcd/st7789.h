#ifndef __ST7789_H__
#define __ST7789_H__

#include "DEV_Config.h"
#include <stdbool.h>
#include <stdint.h>

#define ST7789_WIDTH        240
#define ST7789_HEIGHT       320
#define BATCH_LINES         2   /* Batch lines for st7789_clear */

void st7789_init(void);
void st7789_draw_rectangle(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end, uint16_t color);
void st7789_clear(uint16_t color);

/* Synchronous flush */
void st7789_flush(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end, const uint16_t *color);

/* Asynchronous DMA flush for LVGL display driver */
bool st7789_flush_async(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end, const uint16_t *color);

/* Asynchronous DMA flush for direct 3D/arcade strip blits (wait via DEV_SPI_WaitUserDmaDone) */
bool st7789_flush_user_async(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end, const uint16_t *color);

void st7789_set_windows(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end);
void st7789_write_cmd(uint8_t cmd);
void st7789_write_byte(uint8_t data);
void st7789_write_bytes(const uint8_t *data, uint32_t length);

#endif  // __ST7789_H__
