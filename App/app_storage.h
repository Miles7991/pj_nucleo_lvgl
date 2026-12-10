#ifndef APP_STORAGE_H
#define APP_STORAGE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t best_2048;
    uint32_t best_breakout;
    uint32_t best_snake;
} app_highscores_t;

bool app_storage_init(void);
bool app_storage_remount(void);
bool app_storage_is_mounted(void);

void app_storage_get_scores(app_highscores_t *out);
void app_storage_update_2048(uint32_t score);
void app_storage_update_breakout(uint32_t score);
void app_storage_update_snake(uint32_t score);

bool app_storage_has_txt_ext(const char *filename);

#endif /* APP_STORAGE_H */
