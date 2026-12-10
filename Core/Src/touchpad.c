#include "touchpad.h"
#include "main.h"

/* Hold grace period prevents spurious release if CST816D INT jitters vs LVGL poll period */
#define TOUCH_HOLD_TIMEOUT_MS   50U

static lv_indev_t *indev_touchpad = NULL;

static void touchpad_read(lv_indev_t *indev_drv, lv_indev_data_t *data)
{
    (void)indev_drv;

    static int32_t  last_x = 0;
    static int32_t  last_y = 0;
    static bool     pressed = false;
    static uint32_t last_press_tick = 0U;

    touch_data_t touch_data;
    cst816d_status_t st = cst816d_poll(&touch_data);

    if (st == CST816D_TOUCH_PRESSED && touch_data.touch_num > 0U) {
        last_x = (int32_t)touch_data.coords[0].x;
        last_y = (int32_t)touch_data.coords[0].y;
        last_press_tick = HAL_GetTick();
        pressed = true;
    } else if (st == CST816D_TOUCH_RELEASED) {
        pressed = false;
    } else if (pressed) {
        if ((HAL_GetTick() - last_press_tick) >= TOUCH_HOLD_TIMEOUT_MS) {
            pressed = false;
        }
    }

    data->point.x = last_x;
    data->point.y = last_y;
    data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

void lv_port_indev_init(void)
{
    cst816d_init();

    indev_touchpad = lv_indev_create();
    lv_indev_set_type(indev_touchpad, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev_touchpad, touchpad_read);
}
