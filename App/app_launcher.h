#ifndef APP_LAUNCHER_H
#define APP_LAUNCHER_H

#include <stdint.h>

void app_launcher_start(void);
void app_launcher_show_home(void);
void app_launcher_on_brightness_changed(uint8_t brightness);

#endif /* APP_LAUNCHER_H */
