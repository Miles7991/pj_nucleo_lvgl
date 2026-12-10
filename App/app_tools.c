#include "app_tools.h"
#include "app_config.h"

#if (APP_ACTIVE_MODE == APP_MODE_MINI_HUB)

#include "app_launcher.h"
#include "app_storage.h"
#include "DEV_Config.h"
#include "FreeRTOS.h"
#include "SEGGER_RTT.h"
#include "fatfs.h"
#include "main.h"
#include "lvgl.h"

static lv_timer_t *s_sys_timer = NULL;
static lv_obj_t   *s_bl_slider = NULL;
static lv_obj_t   *s_bl_lbl = NULL;
static lv_obj_t   *s_sys_lbl = NULL;
static lv_obj_t   *s_sd_box = NULL;
static lv_obj_t   *s_viewer_win = NULL;

static void update_sys_info(void)
{
    if (s_sys_lbl == NULL) {
        return;
    }

    size_t heap_free = xPortGetFreeHeapSize();
    size_t heap_min = xPortGetMinimumEverFreeHeapSize();

    lv_mem_monitor_t mon;
    lv_mem_monitor(&mon);

    uint32_t sec = HAL_GetTick() / 1000U;
    uint32_t min = sec / 60U;
    sec %= 60U;

    lv_label_set_text_fmt(s_sys_lbl,
                          "Heap: %uB free (min %uB)\n"
                          "LVGL: %u%% used | Frag: %u%%\n"
                          "Up: %02lu:%02lu   SD: %s",
                          (unsigned)heap_free, (unsigned)heap_min,
                          (unsigned)mon.used_pct, (unsigned)mon.frag_pct,
                          (unsigned long)min, (unsigned long)sec,
                          app_storage_is_mounted() ? "Mounted" : "No Card");
}

static void sys_timer_cb(lv_timer_t *t)
{
    (void)t;
    update_sys_info();
}

static void close_viewer_cb(lv_event_t *e)
{
    (void)e;
    if (s_viewer_win != NULL) {
        lv_obj_delete(s_viewer_win);
        s_viewer_win = NULL;
    }
}

static void file_item_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target_obj(e);
    bool is_dir = (lv_event_get_user_data(e) != NULL);
    const char *fname = lv_list_get_button_text(lv_obj_get_parent(btn), btn);

    if (is_dir || !app_storage_has_txt_ext(fname)) {
        SEGGER_RTT_printf(0, "[Tools] Skip non-txt item: %s\r\n", fname);
        return;
    }

    if (s_viewer_win != NULL) {
        lv_obj_delete(s_viewer_win);
        s_viewer_win = NULL;
    }

    FIL *file = (FIL *)lv_malloc(sizeof(FIL));
    char *buf = (char *)lv_malloc(1024U);
    if (file == NULL || buf == NULL) {
        lv_free(file);
        lv_free(buf);
        return;
    }

    if (f_open(file, fname, FA_READ) == FR_OK) {
        UINT br = 0;
        FRESULT r = f_read(file, buf, 1023U, &br);
        f_close(file);
        if (r == FR_OK) {
            buf[br] = '\0';

            s_viewer_win = lv_win_create(lv_screen_active());
            if (s_viewer_win != NULL) {
                lv_obj_set_size(s_viewer_win, 232, 286);
                lv_obj_center(s_viewer_win);
                lv_win_add_title(s_viewer_win, fname);
                lv_obj_t *cbtn = lv_win_add_button(s_viewer_win, LV_SYMBOL_CLOSE, 34);
                lv_obj_add_event_cb(cbtn, close_viewer_cb, LV_EVENT_CLICKED, NULL);

                lv_obj_t *cont = lv_win_get_content(s_viewer_win);
                lv_obj_set_style_bg_color(cont, lv_color_hex(0x0F172A), 0);
                lv_obj_t *lbl = lv_label_create(cont);
                lv_obj_set_width(lbl, lv_pct(100));
                lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
                lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);
                lv_obj_set_style_text_color(lbl, lv_color_hex(0xE2E8F0), 0);
                lv_label_set_text(lbl, (br > 0U) ? buf : "(Empty file)");
            }
        }
    }

    lv_free(buf);
    lv_free(file);
}

static void populate_sd_list(void)
{
    if (s_sd_box == NULL) {
        return;
    }
    lv_obj_clean(s_sd_box);

    if (!app_storage_is_mounted()) {
        lv_obj_t *msg = lv_label_create(s_sd_box);
        lv_label_set_text(msg, "No SD card mounted.\nInsert card & tap Refr.");
        lv_obj_set_style_text_font(msg, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(msg, lv_color_hex(0x94A3B8), 0);
        lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_center(msg);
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
        lv_obj_t *err = lv_label_create(s_sd_box);
        lv_label_set_text(err, "Failed to open root dir.");
        lv_obj_center(err);
        return;
    }

    lv_obj_t *list = lv_list_create(s_sd_box);
    lv_obj_set_size(list, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(list, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 2, 0);

    uint8_t count = 0;
    while (count < 24U) {
        if (f_readdir(dir, fno) != FR_OK || fno->fname[0] == '\0') {
            break;
        }
        bool is_dir = (fno->fattrib & AM_DIR) != 0;
        lv_obj_t *btn = lv_list_add_button(list, is_dir ? LV_SYMBOL_DIRECTORY : LV_SYMBOL_FILE, fno->fname);
        if (btn != NULL) {
            lv_obj_set_style_bg_color(btn, lv_color_hex(0x0F172A), 0);
            lv_obj_set_style_text_color(btn, lv_color_hex(0xE2E8F0), 0);
            lv_obj_set_style_text_font(btn, &lv_font_montserrat_12, 0);
            lv_obj_set_style_pad_ver(btn, 6, 0);
            lv_obj_add_event_cb(btn, file_item_cb, LV_EVENT_CLICKED, is_dir ? (void *)1 : NULL);
            count++;
        }
    }

    f_closedir(dir);
    lv_free(fno);
    lv_free(dir);

    if (count == 0U) {
        lv_obj_t *empty = lv_label_create(s_sd_box);
        lv_label_set_text(empty, "SD card is empty.");
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(0x94A3B8), 0);
        lv_obj_center(empty);
    }
}

static void bl_slider_cb(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target_obj(e);
    uint8_t val = (uint8_t)lv_slider_get_value(sl);
    DEV_SetBacklight(val);
    if (s_bl_lbl != NULL) {
        lv_label_set_text_fmt(s_bl_lbl, "Backlight: %u%%", val);
    }
}

static void refr_btn_cb(lv_event_t *e)
{
    (void)e;
    app_storage_remount();
    populate_sd_list();
    update_sys_info();
}

static void back_btn_cb(lv_event_t *e)
{
    (void)e;
    app_launcher_show_home();
}

void app_tools_open(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0F172A), 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Top Header */
    lv_obj_t *hdr = lv_obj_create(scr);
    lv_obj_set_pos(hdr, 0, 0);
    lv_obj_set_size(hdr, 240, 34);
    lv_obj_set_style_bg_color(hdr, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_radius(hdr, 0, 0);
    lv_obj_set_style_pad_hor(hdr, 6, 0);
    lv_obj_remove_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *back = lv_button_create(hdr);
    lv_obj_set_size(back, 56, 24);
    lv_obj_align(back, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x334155), 0);
    lv_obj_set_style_radius(back, 6, 0);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_add_event_cb(back, back_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bl = lv_label_create(back);
    lv_label_set_text(bl, "< Home");
    lv_obj_set_style_text_font(bl, &lv_font_montserrat_12, 0);
    lv_obj_center(bl);

    lv_obj_t *ttl = lv_label_create(hdr);
    lv_label_set_text(ttl, "TOOLS & SD");
    lv_obj_set_style_text_font(ttl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(ttl, lv_color_hex(0xA78BFA), 0);
    lv_obj_center(ttl);

    lv_obj_t *rf = lv_button_create(hdr);
    lv_obj_set_size(rf, 48, 24);
    lv_obj_align(rf, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_bg_color(rf, lv_color_hex(0x7C3AED), 0);
    lv_obj_set_style_radius(rf, 6, 0);
    lv_obj_set_style_shadow_width(rf, 0, 0);
    lv_obj_add_event_cb(rf, refr_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rl = lv_label_create(rf);
    lv_label_set_text(rl, "Refr");
    lv_obj_set_style_text_font(rl, &lv_font_montserrat_12, 0);
    lv_obj_center(rl);

    /* Section 1: Backlight Control */
    lv_obj_t *bl_card = lv_obj_create(scr);
    lv_obj_set_pos(bl_card, 8, 40);
    lv_obj_set_size(bl_card, 224, 50);
    lv_obj_set_style_bg_color(bl_card, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_color(bl_card, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(bl_card, 1, 0);
    lv_obj_set_style_radius(bl_card, 10, 0);
    lv_obj_set_style_pad_all(bl_card, 6, 0);
    lv_obj_remove_flag(bl_card, LV_OBJ_FLAG_SCROLLABLE);

    uint8_t cur_bl = DEV_GetBacklight();
    s_bl_lbl = lv_label_create(bl_card);
    lv_obj_set_style_text_font(s_bl_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_bl_lbl, lv_color_hex(0xFBBF24), 0);
    lv_label_set_text_fmt(s_bl_lbl, "Backlight: %u%%", cur_bl);
    lv_obj_align(s_bl_lbl, LV_ALIGN_TOP_LEFT, 4, 0);

    s_bl_slider = lv_slider_create(bl_card);
    lv_slider_set_range(s_bl_slider, 5, 100);
    lv_slider_set_value(s_bl_slider, cur_bl, LV_ANIM_OFF);
    lv_obj_set_size(s_bl_slider, 196, 8);
    lv_obj_align(s_bl_slider, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_obj_set_style_bg_color(s_bl_slider, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bl_slider, lv_color_hex(0xFBBF24), LV_PART_INDICATOR);
    lv_obj_add_event_cb(s_bl_slider, bl_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);

    /* Section 2: System Info */
    lv_obj_t *sys_card = lv_obj_create(scr);
    lv_obj_set_pos(sys_card, 8, 96);
    lv_obj_set_size(sys_card, 224, 64);
    lv_obj_set_style_bg_color(sys_card, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_color(sys_card, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(sys_card, 1, 0);
    lv_obj_set_style_radius(sys_card, 10, 0);
    lv_obj_set_style_pad_all(sys_card, 6, 0);
    lv_obj_remove_flag(sys_card, LV_OBJ_FLAG_SCROLLABLE);

    s_sys_lbl = lv_label_create(sys_card);
    lv_obj_set_style_text_font(s_sys_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_sys_lbl, lv_color_hex(0xCBD5E1), 0);
    lv_obj_align(s_sys_lbl, LV_ALIGN_TOP_LEFT, 2, 0);

    /* Section 3: SD Card Browser */
    s_sd_box = lv_obj_create(scr);
    lv_obj_set_pos(s_sd_box, 8, 166);
    lv_obj_set_size(s_sd_box, 224, 148);
    lv_obj_set_style_bg_color(s_sd_box, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_color(s_sd_box, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(s_sd_box, 1, 0);
    lv_obj_set_style_radius(s_sd_box, 10, 0);
    lv_obj_set_style_pad_all(s_sd_box, 4, 0);
    lv_obj_remove_flag(s_sd_box, LV_OBJ_FLAG_SCROLLABLE);

    update_sys_info();
    populate_sd_list();
    s_sys_timer = lv_timer_create(sys_timer_cb, 1000, NULL);
}

void app_tools_close(void)
{
    if (s_sys_timer != NULL) {
        lv_timer_delete(s_sys_timer);
        s_sys_timer = NULL;
    }
    s_bl_slider = NULL;
    s_bl_lbl = NULL;
    s_sys_lbl = NULL;
    s_sd_box = NULL;
    s_viewer_win = NULL;
}

void app_tools_on_brightness_changed(uint8_t brightness)
{
    if (s_bl_slider != NULL) {
        lv_slider_set_value(s_bl_slider, brightness, LV_ANIM_OFF);
    }
    if (s_bl_lbl != NULL) {
        lv_label_set_text_fmt(s_bl_lbl, "Backlight: %u%%", brightness);
    }
}

#else

void app_tools_open(void) {}
void app_tools_close(void) {}
void app_tools_on_brightness_changed(uint8_t brightness) { (void)brightness; }

#endif
