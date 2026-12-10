#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* Application mode options */
#define APP_MODE_DEMO           0   /* Original LVGL + SD Card Demo (bug-fixed) */
#define APP_MODE_MINI_HUB       1   /* Hardcore 3D Hub (3D Maze, Space Shooter, 3D & FX, Tools) */

/*
 * Master application selector:
 * Change to APP_MODE_DEMO to restore the original demo UI.
 */
#ifndef APP_ACTIVE_MODE
#define APP_ACTIVE_MODE         APP_MODE_MINI_HUB
#endif

/*
 * Boot RGB color screen test:
 * 0 = Fast boot directly into LVGL UI (default)
 * 1 = Flash Red / Green / White before showing UI
 */
#ifndef APP_BOOT_COLOR_TEST
#define APP_BOOT_COLOR_TEST     0
#endif

#endif /* APP_CONFIG_H */
