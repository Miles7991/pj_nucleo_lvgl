#include "app_launcher.h"
#include "app_config.h"

#if (APP_ACTIVE_MODE == APP_MODE_MINI_HUB)

#include "app_storage.h"
#include "app_game_2048.h"
#include "app_game_breakout.h"
#include "app_game_snake.h"
#include "app_tools.h"
#include "DEV_Config.h"
#include "lvgl.h"

typedef enum {
    HUB_PAGE_NONE = 0,
    HUB_PAGE_HOME,
    HUB_PAGE_2048,
    HUB_PAGE_BREAKOUT,
    HUB_PAGE_SNAKE,
    HUB_PAGE_TOOLS,
} hub_page_t;

static hub_page_t  s_cur_page = HUB_PAGE_NONE;
static lv_timer_t *s_home_timer = NULL;
static lv_obj_t   *s_sd_badge = NULL;
static lv_obj_t   *s_sd_badge_lbl = NULL;
static lv_obj_t   *s_bl_slider = NULL;
static lv_obj_t   *s_bl_val_lbl = NULL;
static lv_obj_t   *s_card_sub_2048 = NULL;
static lv_obj_t   *s_card_sub_breakout = NULL;
static lv_obj_t   *s_card_sub_snake = NULL;

static void close_current_page(void)
{
    if (s_home_timer != NULL) {
        lv_timer_delete(s_home_timer);
        s_home_timer = NULL;
    }

    switch (s_cur_page) {
        case HUB_PAGE_2048:     app_game_2048_close();     break;
        case HUB_PAGE_BREAKOUT: app_game_breakout_close(); break;
        case HUB_PAGE_SNAKE:    app_game_snake_close();    break;
        case HUB_PAGE_TOOLS:    app_tools_close();         break;
        default: break;
    }

    s_sd_badge = NULL;
    s_sd_badge_lbl = NULL;
    s_bl_slider = NULL;
    s_bl_val_lbl = NULL;
    s_card_sub_2048 = NULL;
    s_card_sub_breakout = NULL;
    s_card_sub_snake = NULL;

    lv_obj_clean(lv_screen_active());
    s_cur_page = HUB_PAGE_NONE;
}

static void refresh_home_status(void)
{
    if (s_cur_page != HUB_PAGE_HOME) {
        return;
    }

    bool mounted = app_storage_is_mounted();
    if (s_sd_badge != NULL && s_sd_badge_lbl != NULL) {
        lv_obj_set_style_bg_color(s_sd_badge,
                                  mounted ? lv_color_hex(0x065F46) : lv_color_hex(0x334155), 0);
        lv_obj_set_style_text_color(s_sd_badge_lbl,
                                    mounted ? lv_color_hex(0x6EE7B7) : lv_color_hex(0x94A3B8), 0);
        lv_label_set_text(s_sd_badge_lbl, mounted ? "SD OK" : "NO SD");
    }

    app_highscores_t sc;
    app_storage_get_scores(&sc);
    if (s_card_sub_2048 != NULL) {
        lv_label_set_text_fmt(s_card_sub_2048, "Best: %lu", (unsigned long)sc.best_2048);
    }
    if (s_card_sub_breakout != NULL) {
        lv_label_set_text_fmt(s_card_sub_breakout, "Best: %lu", (unsigned long)sc.best_breakout);
    }
    if (s_card_sub_snake != NULL) {
        lv_label_set_text_fmt(s_card_sub_snake, "Best: %lu", (unsigned long)sc.best_snake);
    }
}

static void home_status_timer_cb(lv_timer_t *t)
{
    (void)t;
    refresh_home_status();
}

static void open_page_cb(lv_event_t *e)
{
    hub_page_t target = (hub_page_t)(uintptr_t)lv_event_get_user_data(e);
    close_current_page();

    switch (target) {
        case HUB_PAGE_2048:
            s_cur_page = HUB_PAGE_2048;
            app_game_2048_open();
            break;
        case HUB_PAGE_BREAKOUT:
            s_cur_page = HUB_PAGE_BREAKOUT;
            app_game_breakout_open();
            break;
        case HUB_PAGE_SNAKE:
            s_cur_page = HUB_PAGE_SNAKE;
            app_game_snake_open();
            break;
        case HUB_PAGE_TOOLS:
            s_cur_page = HUB_PAGE_TOOLS;
            app_tools_open();
            break;
        default:
            app_launcher_show_home();
            break;
    }
}

static void home_bl_slider_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target_obj(e);
    uint8_t val = (uint8_t)lv_slider_get_value(slider);
    DEV_SetBacklight(val);
    if (s_bl_val_lbl != NULL) {
        lv_label_set_text_fmt(s_bl_val_lbl, "%u%%", val);
    }
}

static lv_obj_t *create_app_card(lv_obj_t *parent, int32_t x, int32_t y,
                                 uint32_t accent_hex, const char *icon_txt,
                                 const char *title, const char *subtitle,
                                 hub_page_t page, lv_obj_t **out_sub_lbl)
{
    lv_obj_t *card = lv_button_create(parent);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, 106, 102);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x334155), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(card, lv_color_hex(accent_hex), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_pad_all(card, 8, 0);
    lv_obj_set_style_shadow_width(card, 0, 0);
    lv_obj_add_event_cb(card, open_page_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)page);

    /* Accent icon pill */
    lv_obj_t *badge = lv_obj_create(card);
    lv_obj_set_size(badge, 40, 32);
    lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 2);
    lv_obj_set_style_bg_color(badge, lv_color_hex(accent_hex), 0);
    lv_obj_set_style_border_width(badge, 0, 0);
    lv_obj_set_style_radius(badge, 8, 0);
    lv_obj_set_style_pad_all(badge, 0, 0);
    lv_obj_remove_flag(badge, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *ic = lv_label_create(badge);
    lv_label_set_text(ic, icon_txt);
    lv_obj_set_style_text_font(ic, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(ic, lv_color_hex(0x0F172A), 0);
    lv_obj_center(ic);

    /* App title */
    lv_obj_t *lbl = lv_label_create(card);
    lv_label_set_text(lbl, title);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xF8FAFC), 0);
    lv_obj_align(lbl, LV_ALIGN_CENTER, 0, 12);

    /* Subtitle (Best score or info) */
    lv_obj_t *sub = lv_label_create(card);
    lv_label_set_text(sub, subtitle);
    lv_obj_set_style_text_font(sub, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(sub, lv_color_hex(0x94A3B8), 0);
    lv_obj_align(sub, LV_ALIGN_BOTTOM_MID, 0, -2);

    if (out_sub_lbl != NULL) {
        *out_sub_lbl = sub;
    }
    return card;
}

void app_launcher_show_home(void)
{
    close_current_page();
    s_cur_page = HUB_PAGE_HOME;

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* Top Status Bar */
    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_set_pos(bar, 0, 0);
    lv_obj_set_size(bar, 240, 36);
    lv_obj_set_style_bg_color(bar, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_width(bar, 0, 0);
    lv_obj_set_style_radius(bar, 0, 0);
    lv_obj_set_style_pad_hor(bar, 10, 0);
    lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(bar);
    lv_label_set_text(title, "NUCLEO HUB");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x38BDF8), 0);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 0, 0);

    s_sd_badge = lv_obj_create(bar);
    lv_obj_set_size(s_sd_badge, 56, 22);
    lv_obj_align(s_sd_badge, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_border_width(s_sd_badge, 0, 0);
    lv_obj_set_style_radius(s_sd_badge, 11, 0);
    lv_obj_set_style_pad_all(s_sd_badge, 0, 0);
    lv_obj_remove_flag(s_sd_badge, LV_OBJ_FLAG_SCROLLABLE);

    s_sd_badge_lbl = lv_label_create(s_sd_badge);
    lv_obj_set_style_text_font(s_sd_badge_lbl, &lv_font_montserrat_12, 0);
    lv_obj_center(s_sd_badge_lbl);

    /* 2x2 App Cards */
    create_app_card(scr, 10,  46, 0xF59E0B, "2048", "2048",     "Best: 0",
                    HUB_PAGE_2048, &s_card_sub_2048);
    create_app_card(scr, 124, 46, 0x06B6D4, LV_SYMBOL_PLAY, "BREAKOUT", "Best: 0",
                    HUB_PAGE_BREAKOUT, &s_card_sub_breakout);
    create_app_card(scr, 10,  156, 0x10B981, LV_SYMBOL_LOOP, "SNAKE",    "Best: 0",
                    HUB_PAGE_SNAKE, &s_card_sub_snake);
    create_app_card(scr, 124, 156, 0x8B5CF6, LV_SYMBOL_SETTINGS, "TOOLS", "SD & Sys",
                    HUB_PAGE_TOOLS, NULL);

    /* Bottom Quick Backlight Bar */
    lv_obj_t *bl_bar = lv_obj_create(scr);
    lv_obj_set_pos(bl_bar, 10, 268);
    lv_obj_set_size(bl_bar, 220, 42);
    lv_obj_set_style_bg_color(bl_bar, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_color(bl_bar, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(bl_bar, 1, 0);
    lv_obj_set_style_radius(bl_bar, 12, 0);
    lv_obj_set_style_pad_hor(bl_bar, 10, 0);
    lv_obj_remove_flag(bl_bar, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bl_icon = lv_label_create(bl_bar);
    lv_label_set_text(bl_icon, "BL");
    lv_obj_set_style_text_font(bl_icon, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(bl_icon, lv_color_hex(0xFBBF24), 0);
    lv_obj_align(bl_icon, LV_ALIGN_LEFT_MID, 0, 0);

    s_bl_slider = lv_slider_create(bl_bar);
    lv_slider_set_range(s_bl_slider, 5, 100);
    lv_obj_set_width(s_bl_slider, 126);
    lv_obj_align(s_bl_slider, LV_ALIGN_CENTER, -2, 0);
    lv_obj_set_style_bg_color(s_bl_slider, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bl_slider, lv_color_hex(0xFBBF24), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_bl_slider, lv_color_hex(0xFEF3C7), LV_PART_KNOB);
    lv_obj_add_event_cb(s_bl_slider, home_bl_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);

    uint8_t cur_bl = DEV_GetBacklight();
    lv_slider_set_value(s_bl_slider, cur_bl, LV_ANIM_OFF);

    s_bl_val_lbl = lv_label_create(bl_bar);
    lv_obj_set_style_text_font(s_bl_val_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_bl_val_lbl, lv_color_hex(0xE2E8F0), 0);
    lv_label_set_text_fmt(s_bl_val_lbl, "%u%%", cur_bl);
    lv_obj_align(s_bl_val_lbl, LV_ALIGN_RIGHT_MID, 0, 0);

    refresh_home_status();
    s_home_timer = lv_timer_create(home_status_timer_cb, 1000, NULL);
}

void app_launcher_start(void)
{
    app_launcher_show_home();
}

void app_launcher_on_brightness_changed(uint8_t brightness)
{
    if (s_cur_page == HUB_PAGE_HOME) {
        if (s_bl_slider != NULL) {
            lv_slider_set_value(s_bl_slider, brightness, LV_ANIM_OFF);
        }
        if (s_bl_val_lbl != NULL) {
            lv_label_set_text_fmt(s_bl_val_lbl, "%u%%", brightness);
        }
    } else if (s_cur_page == HUB_PAGE_TOOLS) {
        app_tools_on_brightness_changed(brightness);
    }
}

#else

void app_launcher_start(void) {}
void app_launcher_show_home(void) {}
void app_launcher_on_brightness_changed(uint8_t brightness) { (void)brightness; }

#endif /* APP_ACTIVE_MODE == APP_MODE_MINI_HUB */
