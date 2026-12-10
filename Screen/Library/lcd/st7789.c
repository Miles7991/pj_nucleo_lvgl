#include "st7789.h"
#include "spi.h"

#define ST7789_SPI_TIMEOUT_MS 100U

static inline uint16_t swap_uint16(uint16_t val)
{
    return (uint16_t)((val << 8) | (val >> 8));
}

/* Internal unlocked helpers: caller MUST hold SPI2 bus lock and control LCD_CS */
static inline void st7789_write_cmd_unlocked(uint8_t cmd)
{
    LCD_DC_0;
    HAL_SPI_Transmit(&hspi2, &cmd, 1U, ST7789_SPI_TIMEOUT_MS);
}

static inline void st7789_write_data_unlocked(const uint8_t *data, uint32_t len)
{
    LCD_DC_1;
    while (len > 0U) {
        uint16_t chunk = (len > 65535U) ? 65535U : (uint16_t)len;
        HAL_SPI_Transmit(&hspi2, (uint8_t *)data, chunk, ST7789_SPI_TIMEOUT_MS);
        data += chunk;
        len -= chunk;
    }
}

static void st7789_set_windows_unlocked(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end)
{
    uint8_t buffer[4];

    buffer[0] = (uint8_t)(x_start >> 8);
    buffer[1] = (uint8_t)(x_start & 0xFFU);
    buffer[2] = (uint8_t)(x_end >> 8);
    buffer[3] = (uint8_t)(x_end & 0xFFU);
    st7789_write_cmd_unlocked(0x2AU);
    st7789_write_data_unlocked(buffer, 4U);

    buffer[0] = (uint8_t)(y_start >> 8);
    buffer[1] = (uint8_t)(y_start & 0xFFU);
    buffer[2] = (uint8_t)(y_end >> 8);
    buffer[3] = (uint8_t)(y_end & 0xFFU);
    st7789_write_cmd_unlocked(0x2BU);
    st7789_write_data_unlocked(buffer, 4U);

    st7789_write_cmd_unlocked(0x2CU);
}

void st7789_write_bytes(const uint8_t *data, uint32_t length)
{
    if (data == NULL || length == 0U) {
        return;
    }
    DEV_SPI_BusLock();
    LCD_CS_0;
    st7789_write_data_unlocked(data, length);
    LCD_CS_1;
    DEV_SPI_BusUnlock();
}

void st7789_write_byte(uint8_t data)
{
    DEV_SPI_BusLock();
    LCD_CS_0;
    st7789_write_data_unlocked(&data, 1U);
    LCD_CS_1;
    DEV_SPI_BusUnlock();
}

void st7789_write_cmd(uint8_t cmd)
{
    DEV_SPI_BusLock();
    LCD_CS_0;
    st7789_write_cmd_unlocked(cmd);
    LCD_CS_1;
    DEV_SPI_BusUnlock();
}

static void st7789_rst(void)
{
    LCD_RST_1;
    DEV_Delay_ms(50);
    LCD_RST_0;
    DEV_Delay_ms(50);
    LCD_RST_1;
    DEV_Delay_ms(100);
}

void st7789_init(void)
{
    st7789_rst();

    st7789_write_cmd(0x11);     /* Sleep Out */
    DEV_Delay_ms(120);

    st7789_write_cmd(0x36);     /* Memory Data Access Control */
    st7789_write_byte(0x48);    /* BGR order */

    st7789_write_cmd(0x3A);     /* Interface Pixel Format */
    st7789_write_byte(0x05);    /* 16-bit RGB565 */

    st7789_write_cmd(0xF0);     /* Command Set Control */
    st7789_write_byte(0xC3);

    st7789_write_cmd(0xF0);
    st7789_write_byte(0x96);

    st7789_write_cmd(0xB4);
    st7789_write_byte(0x01);

    st7789_write_cmd(0xB7);
    st7789_write_byte(0xC6);

    st7789_write_cmd(0xC0);
    st7789_write_byte(0x80);
    st7789_write_byte(0x45);

    st7789_write_cmd(0xC1);
    st7789_write_byte(0x13);

    st7789_write_cmd(0xC2);
    st7789_write_byte(0xA7);

    st7789_write_cmd(0xC5);
    st7789_write_byte(0x0A);

    st7789_write_cmd(0xE8);
    st7789_write_byte(0x40);
    st7789_write_byte(0x8A);
    st7789_write_byte(0x00);
    st7789_write_byte(0x00);
    st7789_write_byte(0x29);
    st7789_write_byte(0x19);
    st7789_write_byte(0xA5);
    st7789_write_byte(0x33);

    st7789_write_cmd(0xE0);
    st7789_write_byte(0xD0);
    st7789_write_byte(0x08);
    st7789_write_byte(0x0F);
    st7789_write_byte(0x06);
    st7789_write_byte(0x06);
    st7789_write_byte(0x33);
    st7789_write_byte(0x30);
    st7789_write_byte(0x33);
    st7789_write_byte(0x47);
    st7789_write_byte(0x17);
    st7789_write_byte(0x13);
    st7789_write_byte(0x13);
    st7789_write_byte(0x2B);
    st7789_write_byte(0x31);

    st7789_write_cmd(0xE1);
    st7789_write_byte(0xD0);
    st7789_write_byte(0x0A);
    st7789_write_byte(0x11);
    st7789_write_byte(0x0B);
    st7789_write_byte(0x09);
    st7789_write_byte(0x07);
    st7789_write_byte(0x2F);
    st7789_write_byte(0x33);
    st7789_write_byte(0x47);
    st7789_write_byte(0x38);
    st7789_write_byte(0x15);
    st7789_write_byte(0x16);
    st7789_write_byte(0x2C);
    st7789_write_byte(0x32);

    st7789_write_cmd(0xF0);
    st7789_write_byte(0x3C);

    st7789_write_cmd(0xF0);
    st7789_write_byte(0x69);

    DEV_Delay_ms(120);

    st7789_write_cmd(0x21);     /* Display Inversion On */
    st7789_write_cmd(0x29);     /* Display On */
}

void st7789_set_windows(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end)
{
    DEV_SPI_BusLock();
    LCD_CS_0;
    st7789_set_windows_unlocked(x_start, y_start, x_end, y_end);
    LCD_CS_1;
    DEV_SPI_BusUnlock();
}

void st7789_draw_rectangle(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end, uint16_t color)
{
    if (x_start >= ST7789_WIDTH || y_start >= ST7789_HEIGHT || x_start > x_end || y_start > y_end) {
        return;
    }
    if (x_end >= ST7789_WIDTH) {
        x_end = ST7789_WIDTH - 1U;
    }
    if (y_end >= ST7789_HEIGHT) {
        y_end = ST7789_HEIGHT - 1U;
    }

    uint16_t width = (uint16_t)(x_end - x_start + 1U);
    uint16_t height = (uint16_t)(y_end - y_start + 1U);
    uint16_t line_buf[ST7789_WIDTH];
    uint16_t swapped = swap_uint16(color);

    for (uint16_t i = 0; i < width; i++) {
        line_buf[i] = swapped;
    }

    DEV_SPI_BusLock();
    LCD_CS_0;
    st7789_set_windows_unlocked(x_start, y_start, x_end, y_end);
    for (uint16_t i = 0; i < height; i++) {
        st7789_write_data_unlocked((const uint8_t *)line_buf, (uint32_t)width * 2U);
    }
    LCD_CS_1;
    DEV_SPI_BusUnlock();
}

void st7789_flush(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end, const uint16_t *color)
{
    uint32_t width = (uint32_t)(x_end - x_start + 1U);
    uint32_t height = (uint32_t)(y_end - y_start + 1U);
    uint32_t size = width * height * 2U;

    DEV_SPI_BusLock();
    LCD_CS_0;
    st7789_set_windows_unlocked(x_start, y_start, x_end, y_end);
    st7789_write_data_unlocked((const uint8_t *)color, size);
    LCD_CS_1;
    DEV_SPI_BusUnlock();
}

static bool st7789_flush_dma_common(uint16_t x_start, uint16_t y_start,
                                    uint16_t x_end, uint16_t y_end,
                                    const uint16_t *color, bool use_user_channel)
{
    uint32_t width = (uint32_t)(x_end - x_start + 1U);
    uint32_t height = (uint32_t)(y_end - y_start + 1U);
    uint32_t size = width * height * 2U;

    DEV_SPI_BusLock();
    LCD_CS_0;
    st7789_set_windows_unlocked(x_start, y_start, x_end, y_end);

    if (size <= 65535U) {
        LCD_DC_1;
        bool ok = use_user_channel ? DEV_SPI_StartUserDma((const uint8_t *)color, (uint16_t)size)
                                   : DEV_SPI_StartLcdDma((const uint8_t *)color, (uint16_t)size);
        if (ok) {
            /* CS release & bus unlock happen in HAL_SPI_TxCpltCallback */
            return true;
        }
    }

    /* Fallback to synchronous transfer if >64KB or DMA start failed */
    st7789_write_data_unlocked((const uint8_t *)color, size);
    LCD_CS_1;
    DEV_SPI_BusUnlock();
    return false;
}

bool st7789_flush_async(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end, const uint16_t *color)
{
    return st7789_flush_dma_common(x_start, y_start, x_end, y_end, color, false);
}

bool st7789_flush_user_async(uint16_t x_start, uint16_t y_start, uint16_t x_end, uint16_t y_end, const uint16_t *color)
{
    return st7789_flush_dma_common(x_start, y_start, x_end, y_end, color, true);
}

void st7789_clear(uint16_t color)
{
    uint16_t buf[ST7789_WIDTH * BATCH_LINES];
    uint16_t swapped = swap_uint16(color);

    for (uint32_t i = 0; i < (uint32_t)(ST7789_WIDTH * BATCH_LINES); i++) {
        buf[i] = swapped;
    }

    uint16_t total_batches = ST7789_HEIGHT / BATCH_LINES;
    uint16_t remaining_lines = ST7789_HEIGHT % BATCH_LINES;

    DEV_SPI_BusLock();
    LCD_CS_0;
    st7789_set_windows_unlocked(0U, 0U, ST7789_WIDTH - 1U, ST7789_HEIGHT - 1U);

    for (uint16_t i = 0; i < total_batches; i++) {
        st7789_write_data_unlocked((const uint8_t *)buf, (uint32_t)ST7789_WIDTH * 2U * BATCH_LINES);
    }

    if (remaining_lines > 0U) {
        st7789_write_data_unlocked((const uint8_t *)buf, (uint32_t)ST7789_WIDTH * 2U * remaining_lines);
    }

    LCD_CS_1;
    DEV_SPI_BusUnlock();
}
