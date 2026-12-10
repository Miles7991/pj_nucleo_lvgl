#include "app_storage.h"
#include "fatfs.h"
#include "SEGGER_RTT.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define APP_SCORE_FILENAME  "SCORES.TXT"

static volatile bool    s_sd_mounted = false;
static app_highscores_t s_scores = {0};

static void app_storage_load_from_sd(void)
{
    FIL file;
    UINT br = 0;
    char buf[128];

    if (!s_sd_mounted) {
        return;
    }

    if (f_open(&file, APP_SCORE_FILENAME, FA_READ) != FR_OK) {
        return;
    }

    if (f_read(&file, buf, sizeof(buf) - 1U, &br) == FR_OK && br > 0U) {
        buf[br] = '\0';
        char *p;
        if ((p = strstr(buf, "MAZE3D=")) != NULL) {
            uint32_t v = (uint32_t)strtoul(p + 7, NULL, 10);
            if (v > s_scores.best_maze3d) s_scores.best_maze3d = v;
        }
        if ((p = strstr(buf, "SHOOTER=")) != NULL) {
            uint32_t v = (uint32_t)strtoul(p + 8, NULL, 10);
            if (v > s_scores.best_shooter) s_scores.best_shooter = v;
        }
    }

    f_close(&file);
}

static void app_storage_save_to_sd(void)
{
    FIL file;
    UINT bw = 0;
    char buf[80];

    if (!s_sd_mounted) {
        return;
    }

    int len = snprintf(buf, sizeof(buf),
                       "MAZE3D=%lu\r\nSHOOTER=%lu\r\n",
                       (unsigned long)s_scores.best_maze3d,
                       (unsigned long)s_scores.best_shooter);
    if (len <= 0) {
        return;
    }

    if (f_open(&file, APP_SCORE_FILENAME, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK) {
        if (f_write(&file, buf, (UINT)len, &bw) != FR_OK || bw == 0U) {
            SEGGER_RTT_printf(0, "[SD] Failed to write %s\r\n", APP_SCORE_FILENAME);
        }
        f_close(&file);
    }
}

bool app_storage_init(void)
{
    FRESULT res = f_mount(&USERFatFS, (TCHAR const *)USERPath, 1);
    if (res == FR_OK) {
        s_sd_mounted = true;
        SEGGER_RTT_printf(0, "[SD] Mounted successfully.\r\n");
        app_storage_load_from_sd();
    } else {
        s_sd_mounted = false;
        SEGGER_RTT_printf(0, "[SD] No card / mount failed (err=%d), running in RAM-only mode.\r\n", res);
    }
    return s_sd_mounted;
}

bool app_storage_remount(void)
{
    f_mount(NULL, (TCHAR const *)USERPath, 0);
    s_sd_mounted = false;
    return app_storage_init();
}

bool app_storage_is_mounted(void)
{
    return s_sd_mounted;
}

void app_storage_get_scores(app_highscores_t *out)
{
    if (out != NULL) {
        *out = s_scores;
    }
}

void app_storage_update_maze3d(uint32_t level)
{
    if (level > s_scores.best_maze3d) {
        s_scores.best_maze3d = level;
        app_storage_save_to_sd();
    }
}

void app_storage_update_shooter(uint32_t score)
{
    if (score > s_scores.best_shooter) {
        s_scores.best_shooter = score;
        app_storage_save_to_sd();
    }
}

bool app_storage_has_txt_ext(const char *filename)
{
    if (filename == NULL) {
        return false;
    }
    size_t len = strlen(filename);
    if (len < 4U) {
        return false;
    }
    const char *ext = filename + (len - 4U);
    return (ext[0] == '.' &&
            tolower((unsigned char)ext[1]) == 't' &&
            tolower((unsigned char)ext[2]) == 'x' &&
            tolower((unsigned char)ext[3]) == 't');
}
