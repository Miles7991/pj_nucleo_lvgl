#ifndef __LCD_H__
#define __LCD_H__

#include "lvgl.h"
#include "st7789.h"

void          lv_port_display_init(void);
lv_display_t *lv_port_get_display(void);

#endif /* __LCD_H__ */
