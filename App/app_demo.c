#include "app_demo.h"
#include "app_config.h"

#if (APP_ACTIVE_MODE == APP_MODE_DEMO)

#include "app_storage.h"
#include "DEV_Config.h"
#include "SEGGER_RTT.h"
#include "fatfs.h"
#include "lvgl.h"

static lv_obj_t *s_slider = NULL;
static lv_obj_t *s_sldlabel = NULL;
static lv_obj_t *s_file_list_win = NULL;

static void btn_event_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        static uint8_t cnt = 0;
        cnt++;
        lv_obj_t *btn = lv_event_get_target_obj(e);
        lv_obj_t *label = lv_obj_get_child(btn, 0);
        lv_label_set_text_fmt(label, "Button: %u", cnt);
    }
}

static void slider_event_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target_obj(e);
    uint8_t brightness = (uint8_t)lv_slider_get_value(slider);
    lv_label_set_text_fmt(s_sldlabel, "bright:%u%%", brightness);
    lv_obj_align_to(s_sldlabel, slider, LV_ALIGN_OUT_TOP_MID, 0, -15);
    DEV_SetBacklight(brightness);
}

static void close_win_event_cb(lv_event_t *e)
{
    (void)e;
    if (s_file_list_win != NULL) {
        lv_obj_delete(s_file_list_win);
        s_file_list_win = NULL;
    }
}

static void close_sub_win_cb(lv_event_t *e)
{
    lv_obj_t *win = (lv_obj_t *)lv_event_get_user_data(e);
    if (win != NULL) {
        lv_obj_delete(win);
    }
}

static void file_list_event_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    bool is_dir = (lv_event_get_user_data(e) != NULL);
    const char *filename = lv_list_get_button_text(lv_obj_get_parent(obj), obj);

    SEGGER_RTT_printf(0, "[Demo] Selected %s: %s\r\n", is_dir ? "dir" : "file", filename);
    if (is_dir || !app_storage_has_txt_ext(filename)) {
        return;
    }

    FIL *file = (FIL *)lv_malloc(sizeof(FIL));
    char *text_buf = (char *)lv_malloc(512U);
    if (file == NULL || text_buf == NULL) {
        lv_free(file);
        lv_free(text_buf);
        return;
    }

    FRESULT res = f_open(file, filename, FA_READ);
    if (res == FR_OK) {
        UINT br = 0;
        res = f_read(file, text_buf, 511U, &br);
        f_close(file);
        if (res == FR_OK) {
            text_buf[br] = '\0';
            lv_obj_t *win = lv_win_create(lv_screen_active());
            if (win != NULL) {
                lv_obj_set_size(win, 224, 240);
                lv_obj_center(win);
                lv_win_add_title(win, filename);
                lv_obj_t *btn = lv_win_add_button(win, LV_SYMBOL_CLOSE, 36);
                lv_obj_add_event_cb(btn, close_sub_win_cb, LV_EVENT_CLICKED, win);

                lv_obj_t *cont = lv_win_get_content(win);
                lv_obj_t *label = lv_label_create(cont);
                if (label != NULL) {
                    lv_label_set_text(label, text_buf);
                    lv_obj_set_width(label, lv_pct(100));
                    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
                }
            }
        }
    } else {
        SEGGER_RTT_printf(0, "[Demo] Failed to open %s, err=%d\r\n", filename, res);
    }

    lv_free(text_buf);
    lv_free(file);
}

static void sd_btn_event_cb(lv_event_t *e)
{
    (void)e;

    if (s_file_list_win != NULL) {
        lv_obj_delete(s_file_list_win);
        s_file_list_win = NULL;
    }

    if (!app_storage_is_mounted() && !app_storage_remount()) {
        s_file_list_win = lv_win_create(lv_screen_active());
        if (s_file_list_win != NULL) {
            lv_obj_set_size(s_file_list_win, 220, 140);
            lv_obj_center(s_file_list_win);
            lv_win_add_title(s_file_list_win, "SD Card");
            lv_obj_t *close_btn = lv_win_add_button(s_file_list_win, LV_SYMBOL_CLOSE, 36);
            lv_obj_add_event_cb(close_btn, close_win_event_cb, LV_EVENT_CLICKED, NULL);
            lv_obj_t *lbl = lv_label_create(lv_win_get_content(s_file_list_win));
            lv_label_set_text(lbl, "No SD card detected.");
            lv_obj_center(lbl);
        }
        return;
    }

    DIR *dir = (DIR *)lv_malloc(sizeof(DIR));
    FILINFO *fno = (FILINFO *)lv_malloc(sizeof(FILINFO));
    if (dir == NULL || fno == NULL) {
        lv_free(dir);
        lv_free(fno);
        return;
    }

    if (f_opendir(dir, "/") != FR_OK) {
        lv_free(dir);
        lv_free(fno);
        return;
    }

    s_file_list_win = lv_win_create(lv_screen_active());
    if (s_file_list_win == NULL) {
        f_closedir(dir);
        lv_free(dir);
        lv_free(fno);
        return;
    }
    lv_obj_set_size(s_file_list_win, 232, 260);
    lv_obj_center(s_file_list_win);
    lv_win_add_title(s_file_list_win, "SD Card Files");
    lv_obj_t *close_btn = lv_win_add_button(s_file_list_win, LV_SYMBOL_CLOSE, 36);
    lv_obj_add_event_cb(close_btn, close_win_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *cont = lv_win_get_content(s_file_list_win);
    lv_obj_t *list = lv_list_create(cont);
    if (list == NULL) {
        lv_obj_delete(s_file_list_win);
        s_file_list_win = NULL;
        f_closedir(dir);
        lv_free(dir);
        lv_free(fno);
        return;
    }
    lv_obj_set_size(list, lv_pct(100), lv_pct(100));

    uint8_t file_count = 0;
    while (file_count < 16U) {
        if (f_readdir(dir, fno) != FR_OK || fno->fname[0] == '\0') {
            break;
        }
        bool is_dir = (fno->fattrib & AM_DIR) != 0;
        lv_obj_t *btn = lv_list_add_button(list, is_dir ? LV_SYMBOL_DIRECTORY : LV_SYMBOL_FILE, fno->fname);
        if (btn != NULL) {
            lv_obj_add_event_cb(btn, file_list_event_cb, LV_EVENT_CLICKED, is_dir ? (void *)1 : NULL);
            file_count++;
        }
    }

    f_closedir(dir);
    lv_free(fno);
    lv_free(dir);
}

void app_demo_start(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_white(), 0);

    /* Red square */
    lv_obj_t *test_rect = lv_obj_create(scr);
    lv_obj_set_size(test_rect, 50, 50);
    lv_obj_set_style_bg_color(test_rect, lv_palette_main(LV_PALETTE_RED), 0);
    lv_obj_set_style_bg_opa(test_rect, LV_OPA_COVER, 0);
    lv_obj_align(test_rect, LV_ALIGN_TOP_RIGHT, 0, 0);

    /* HSY label */
    lv_obj_t *label = lv_label_create(scr);
    lv_label_set_text(label, "HSY");
    lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(label, lv_color_black(), 0);
    lv_obj_align_to(label, test_rect, LV_ALIGN_OUT_LEFT_MID, -10, 0);

    /* Yellow square */
    lv_obj_t *test_rect1 = lv_obj_create(scr);
    lv_obj_set_size(test_rect1, 50, 50);
    lv_obj_set_style_bg_color(test_rect1, lv_palette_main(LV_PALETTE_YELLOW), 0);
    lv_obj_set_style_bg_opa(test_rect1, LV_OPA_COVER, 0);
    lv_obj_align(test_rect1, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    /* Counter button */
    lv_obj_t *btn = lv_button_create(scr);
    lv_obj_align(btn, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    lv_obj_set_size(btn, 120, 50);
    lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *btnlabel = lv_label_create(btn);
    lv_label_set_text(btnlabel, "Button");
    lv_obj_center(btnlabel);

    /* SD card button */
    lv_obj_t *sd_btn = lv_button_create(scr);
    lv_obj_align(sd_btn, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_obj_set_size(sd_btn, 120, 50);
    lv_obj_add_event_cb(sd_btn, sd_btn_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *sd_label = lv_label_create(sd_btn);
    lv_label_set_text(sd_label, "SD Files");
    lv_obj_center(sd_label);

    /* Backlight slider */
    s_slider = lv_slider_create(scr);
    lv_slider_set_range(s_slider, 5, 100);
    lv_obj_set_width(s_slider, 200);
    lv_obj_center(s_slider);
    lv_obj_add_event_cb(s_slider, slider_event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    s_sldlabel = lv_label_create(scr);
    uint8_t cur_bl = DEV_GetBacklight();
    lv_slider_set_value(s_slider, cur_bl, LV_ANIM_OFF);
    lv_label_set_text_fmt(s_sldlabel, "bright:%u%%", cur_bl);
    lv_obj_align_to(s_sldlabel, s_slider, LV_ALIGN_OUT_TOP_MID, 0, -15);
}

void app_demo_on_brightness_changed(uint8_t brightness)
{
    if (s_slider != NULL && s_sldlabel != NULL) {
        lv_slider_set_value(s_slider, brightness, LV_ANIM_OFF);
        lv_label_set_text_fmt(s_sldlabel, "bright:%u%%", brightness);
        lv_obj_align_to(s_sldlabel, s_slider, LV_ALIGN_OUT_TOP_MID, 0, -15);
    }
}

#else

void app_demo_start(void) {}
void app_demo_on_brightness_changed(uint8_t brightness) { (void)brightness; }

#endif /* APP_ACTIVE_MODE == APP_MODE_DEMO */
