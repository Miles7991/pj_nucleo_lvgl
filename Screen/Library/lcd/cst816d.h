#ifndef __CST816D_H__
#define __CST816D_H__

#include "DEV_Config.h"
#include <stdbool.h>
#include <stdint.h>

#define CST816D_ADDR            0x15
#define CST816D_ID_REG          0xA7

#define CST816D_TOUCH_NUM_REG   0x02
#define CST816D_TOUCH_XH_REG    0x03
#define CST816D_TOUCH_XL_REG    0x04
#define CST816D_TOUCH_YH_REG    0x05
#define CST816D_TOUCH_YL_REG    0x06

#define CST816D_TOUCH_MAX_NUM   1

typedef struct {
    uint16_t x;
    uint16_t y;
} touch_coords_t;

typedef struct {
    touch_coords_t coords[CST816D_TOUCH_MAX_NUM];
    uint16_t       touch_num;
} touch_data_t;

typedef enum {
    CST816D_NO_EVENT = 0,       /* No new EXTI interrupt since last read */
    CST816D_TOUCH_PRESSED,      /* Valid touch point read */
    CST816D_TOUCH_RELEASED,     /* Chip reported 0 touch points (explicit release) */
} cst816d_status_t;

void             cst816d_init(void);
cst816d_status_t cst816d_poll(touch_data_t *touch_data);
bool             get_touch_data(touch_data_t *touch_data);
void             cst816d_touch_int_cb(void);

#endif  // __CST816D_H__
