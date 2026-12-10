#include "cst816d.h"
#include "st7789.h"

static volatile bool cst816d_read_flag = false;
static bool          cst816d_int_enable = true;

static bool cst816d_read(uint8_t reg_addr, uint8_t *data, uint32_t length)
{
    return I2C_Read_nByte(reg_addr, data, length);
}

cst816d_status_t cst816d_poll(touch_data_t *touch_data)
{
    uint8_t buff[5] = {0};

    if (touch_data == NULL) {
        return CST816D_NO_EVENT;
    }

    if (cst816d_int_enable) {
        if (!cst816d_read_flag) {
            return CST816D_NO_EVENT;
        }
        /* Clear flag BEFORE I2C read so a new EXTI arriving mid-read is not lost */
        cst816d_read_flag = false;
    }

    /* Single contiguous 5-byte I2C read: 0x02(NUM), 0x03(XH), 0x04(XL), 0x05(YH), 0x06(YL) */
    if (!cst816d_read(CST816D_TOUCH_NUM_REG, buff, sizeof(buff))) {
        touch_data->touch_num = 0;
        return CST816D_NO_EVENT;
    }

    uint8_t touch_num = buff[0];
    if (touch_num == 0U || touch_num > CST816D_TOUCH_MAX_NUM) {
        touch_data->touch_num = 0;
        return CST816D_TOUCH_RELEASED;
    }

    uint16_t x = (uint16_t)((((uint16_t)buff[1] & 0x0FU) << 8) | buff[2]);
    uint16_t y = (uint16_t)((((uint16_t)buff[3] & 0x0FU) << 8) | buff[4]);

    if (x >= ST7789_WIDTH) {
        x = ST7789_WIDTH - 1U;
    }
    if (y >= ST7789_HEIGHT) {
        y = ST7789_HEIGHT - 1U;
    }

    touch_data->touch_num = touch_num;
    touch_data->coords[0].x = x;
    touch_data->coords[0].y = y;

    return CST816D_TOUCH_PRESSED;
}

bool get_touch_data(touch_data_t *touch_data)
{
    return (cst816d_poll(touch_data) == CST816D_TOUCH_PRESSED);
}

/* Called from EXTI9_5 ISR */
void cst816d_touch_int_cb(void)
{
    cst816d_read_flag = true;
}

static void cst816d_touch_rst(void)
{
    TP_RST_0;
    DEV_Delay_ms(20);
    TP_RST_1;
    DEV_Delay_ms(100);
}

void cst816d_init(void)
{
    uint8_t id = 0;

    cst816d_read_flag = false;
    cst816d_touch_rst();

    if (cst816d_read(CST816D_ID_REG, &id, 1U) && id != 0U) {
        LCD_DEBUG("cst816d id: 0x%02x\r\n", id);
    }

    cst816d_int_enable = true;
}
