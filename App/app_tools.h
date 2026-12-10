#ifndef APP_TOOLS_H
#define APP_TOOLS_H

#include <stdint.h>

void app_tools_open(void);
void app_tools_close(void);
void app_tools_on_brightness_changed(uint8_t brightness);

#endif /* APP_TOOLS_H */
