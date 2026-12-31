#include <stdio.h>
#include <string.h>

#include "pages.h"

static const char *without_scheme(const char *url)
{
    const char *separator = strstr(url, "://");
    return separator != NULL ? separator + 3 : url;
}

static void setting(lv_obj_t *area, int *y, const char *symbol, const char *label, const char *value, page_t page)
{
    lv_obj_t *obj = panel(area, 8, *y, 304, 52, C_PANEL);
    lv_obj_set_style_bg_color(obj, lv_color_hex(C_INPUT), LV_STATE_PRESSED);
    on_click(obj, on_open, (void *)(intptr_t)page);
    icon(obj, 12, 16, C_MUTED, symbol);
    text(obj, 44, 7, 216, 20, &font_md, C_FG, label);
    text(obj, 44, 27, 216, 18, &font_sm, C_MUTED, value);
    icon(obj, 272, 16, C_MUTED, ICON_CHEVRON_RIGHT);
    *y += 56;
}

static const char *update_frequency(char *out, size_t size, int every_h)
{
    return every_h == 0 ? tr(T_WHEN_YOU_ASK) : tr_count(out, size, T_EVERY_HOURS, every_h);
}

void page_settings(lv_obj_t *root)
{
    const store_t *store = plat_store();
    char value[300];
    header(root, tr(T_SETTINGS));
    lv_obj_t *area = scroll_area(root);
    int y = 0;
    snprintf(value, sizeof(value), tr(T_ON_PERCENT), ui_prefs.volume);
    setting(area, &y, ui_prefs.sound ? ICON_VOLUME_2 : ICON_VOLUME_X, tr(T_SOUND),
            ui_prefs.sound ? value : tr(T_OFF), PAGE_SOUND);
    snprintf(value, sizeof(value), tr(T_BRIGHTNESS_VALUES), ui_prefs.brightness, ui_prefs.brightness_incident);
    setting(area, &y, ICON_SUN, tr(T_BRIGHTNESS), value, PAGE_BRIGHTNESS);
    setting(area, &y, ICON_LANGUAGES, tr(T_LANGUAGE), lang_name(ui_prefs.language), PAGE_LANGUAGE);
    setting(area, &y, ICON_WIFI, tr(T_WIFI), store->ssid, PAGE_WIFI);
    snprintf(value, sizeof(value), "%s · %s", without_scheme(store->server), store->org_name);
    setting(area, &y, ICON_SERVER, "SolidPing", value, PAGE_SOLIDPING);
    const update_t *update = &store->update;
    setting(area, &y, ICON_REFRESH_CW, tr(T_UPDATES),
            update->possible ? update_frequency(value, sizeof(value), update->every_h) : tr(T_NOT_IN_BUILD), PAGE_UPDATES);
    snprintf(value, sizeof(value), tr(T_VERSION_N), plat_version());
    setting(area, &y, ICON_INFO, tr(T_ABOUT), value, PAGE_ABOUT);
    box(area, 0, y, 1, 4);
}

static void switch_card(lv_obj_t *root, int y, const char *label, bool on, lv_event_cb_t callback)
{
    lv_obj_t *card = panel(root, 8, y, 304, 52, C_PANEL);
    lv_obj_set_style_bg_color(card, lv_color_hex(C_INPUT), LV_STATE_PRESSED);
    on_click(card, callback, NULL);
    text(card, 12, 16, 200, 20, &font_md, C_FG, label);
    lv_obj_t *toggle = lv_switch_create(card);
    lv_obj_set_pos(toggle, 240, 12);
    lv_obj_set_size(toggle, 52, 28);
    lv_obj_set_clickable(toggle, false);
    lv_obj_set_state(toggle, LV_STATE_CHECKED, on);
    set_fill(toggle, on ? C_PRIMARY_FILL : C_INPUT);
    lv_obj_set_style_radius(toggle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(toggle, lv_color_hex(C_WHITE), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(toggle, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(toggle, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(toggle, -4, LV_PART_KNOB);
}

// A slider that goes from one step to 100%, with its value above it.
typedef struct {
    uint8_t *value;
    int step;
    void (*moved)(int value);
    void (*released)(void);
} range_t;

static void on_range(lv_event_t *event)
{
    lv_obj_t *slider = lv_event_get_target_obj(event);
    const range_t *range = lv_event_get_user_data(event);
    // PRESS_LOST: a second finger took the touch away (report a problem).
    if (lv_event_get_code(event) == LV_EVENT_RELEASED || lv_event_get_code(event) == LV_EVENT_PRESS_LOST) {
        range->released();
        return;
    }
    int value = lv_slider_get_value(slider) * range->step;
    if (value != *range->value) {
        *range->value = value;
        lv_label_set_text_fmt(lv_obj_get_sibling(slider, -1), "%d%%", value);
        ui_prefs_changed();
    }
    if (range->moved != NULL) {
        range->moved(value);
    }
}

static void range_card(lv_obj_t *root, int y, const char *label, const range_t *range, bool enabled)
{
    lv_obj_t *card = panel(root, 8, y, 304, 88, C_PANEL);
    char value[8];
    text(card, 12, 10, 200, 20, &font_md, C_FG, label);
    snprintf(value, sizeof(value), "%d%%", *range->value);
    align_right(text(card, 212, 10, 80, 20, &font_md, C_MUTED, value));
    lv_obj_t *slider = lv_slider_create(card);
    lv_obj_set_pos(slider, 16, 54);
    lv_obj_set_size(slider, 272, 8);
    lv_obj_set_ext_click_area(slider, 18);
    lv_slider_set_range(slider, 1, 100 / range->step);
    lv_slider_set_value(slider, *range->value / range->step, LV_ANIM_OFF);
    set_fill(slider, C_INPUT);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(slider, lv_color_hex(C_PRIMARY), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(C_WHITE), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(slider, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider, 10, LV_PART_KNOB);
    lv_obj_add_event_cb(slider, on_range, LV_EVENT_VALUE_CHANGED, (void *)range);
    lv_obj_add_event_cb(slider, on_range, LV_EVENT_RELEASED, (void *)range);
    lv_obj_add_event_cb(slider, on_range, LV_EVENT_PRESS_LOST, (void *)range);
    if (!enabled) {
        lv_obj_set_style_opa_layered(card, LV_OPA_40, 0);
        lv_obj_set_clickable(slider, false);
    }
}

static void play_sample(void)
{
    plat_play(SOUND_RED, ui_prefs.volume);
}

static void on_sound(lv_event_t *event)
{
    ui_prefs.sound = !ui_prefs.sound;
    ui_prefs_changed();
    if (ui_prefs.sound) {
        play_sample();
    }
    ui_redraw();
}

void page_sound(lv_obj_t *root)
{
    static const range_t range = {&ui_prefs.volume, 10, NULL, play_sample};
    header(root, tr(T_SOUND));
    switch_card(root, 48, tr(T_SOUND), ui_prefs.sound, on_sound);
    range_card(root, 104, tr(T_LEVEL), &range, ui_prefs.sound);
    text(root, 16, 200, 288, 18, &font_sm, C_MUTED, tr(T_PLAYED_ONCE));
}

static void end_try(void)
{
    ui_try_brightness(0);
}

void page_brightness(lv_obj_t *root)
{
    static const range_t normal = {&ui_prefs.brightness, 5, ui_try_brightness, end_try};
    static const range_t incident = {&ui_prefs.brightness_incident, 5, ui_try_brightness, end_try};
    header(root, tr(T_BRIGHTNESS));
    range_card(root, 48, tr(T_NORMAL), &normal, true);
    range_card(root, 144, tr(T_DURING_INCIDENT), &incident, true);
}

// A line of a list where one is chosen.
static lv_obj_t *choice(lv_obj_t *area, int *y, const char *label, bool chosen, lv_event_cb_t callback, int value)
{
    lv_obj_t *obj = panel(area, 8, *y, 304, 44, C_PANEL);
    lv_obj_set_style_bg_color(obj, lv_color_hex(C_INPUT), LV_STATE_PRESSED);
    text(obj, 12, 12, 248, 20, &font_md, C_FG, label);
    if (chosen) {
        icon(obj, 272, 12, C_PRIMARY, ICON_CHECK);
    }
    on_click(obj, callback, (void *)(intptr_t)value);
    *y += 48;
    return obj;
}

static void on_language(lv_event_t *event)
{
    ui_prefs.language = (uint8_t)(intptr_t)lv_event_get_user_data(event);
    lang_set(ui_prefs.language);
    ui_prefs_changed();
    if (ui_page() == PAGE_SETUP_LANGUAGE) {
        ui_open(PAGE_NETWORKS, NULL);
    } else {
        ui_back();
    }
}

void page_language(lv_obj_t *root)
{
    header(root, tr(T_LANGUAGE));
    lv_obj_t *area = scroll_area(root);
    int y = 0;
    for (int i = 0; i < LANGUAGES; i++) {
        choice(area, &y, lang_name(i), i == ui_prefs.language && ui_page() == PAGE_LANGUAGE, on_language, i);
    }
    box(area, 0, y, 1, 4);
}

static void info(lv_obj_t *root, int *y, const char *label, const char *value)
{
    text(root, 16, *y, 112, 28, &font_sm, C_MUTED, label);
    text(root, 132, *y, 172, 28, &font_md, C_FG, value);
    *y += 28;
}

void page_wifi(lv_obj_t *root)
{
    const store_t *store = plat_store();
    header(root, tr(T_WIFI));
    int y = 48;
    info(root, &y, tr(T_NETWORK), store->ssid);
    if (store->online) {
        info(root, &y, tr(T_SIGNAL),
             tr(store->rssi >= -60 ? T_STRONG : store->rssi >= -70 ? T_GOOD : T_WEAK));
        info(root, &y, tr(T_ADDRESS), store->address);
    } else {
        info(root, &y, tr(T_SIGNAL), tr(T_NOT_CONNECTED));
    }
    button(root, 8, 188, 304, 44, BUTTON_MAIN, tr(T_CHANGE_NETWORK), on_open, (void *)PAGE_NETWORKS);
}

static void on_show_heard(lv_event_t *event)
{
    ui_prefs.show_heard = !ui_prefs.show_heard;
    ui_prefs_changed();
    ui_redraw();
}

void page_solidping(lv_obj_t *root)
{
    const store_t *store = plat_store();
    static const text_id_t links[] = {T_NOT_LIVE, T_LIVE, T_EVERY_30_S};
    header(root, "SolidPing");
    int y = 48;
    info(root, &y, tr(T_SERVER), without_scheme(store->server));
    info(root, &y, tr(T_ORGANIZATION), store->org_name);
    info(root, &y, tr(T_CONNECTION), tr(links[ui_stale() ? LINK_DOWN : store->link]));
    switch_card(root, 132, tr(T_SHOW_HEARD), ui_prefs.show_heard, on_show_heard);
    lv_obj_t *out = button(root, 8, 188, 304, 44, BUTTON_PLAIN, tr(T_SIGN_OUT), on_open, (void *)PAGE_SIGN_OUT);
    lv_obj_set_style_text_color(lv_obj_get_child(out, 0), lv_color_hex(C_DOWN), 0);
}

static void on_sign_out(lv_event_t *event)
{
    plat_sign_out();
    ui_home(PAGE_NETWORKS);
    ui_open(PAGE_SERVER, NULL);
}

void page_sign_out(lv_obj_t *root)
{
    char value[100];
    snprintf(value, sizeof(value), tr(T_SIGN_OUT_OF), plat_store()->org_name);
    message(root, ICON_LOG_OUT, value, tr(T_SIGN_OUT_TEXT));
    button(root, 8, 188, 148, 44, BUTTON_PLAIN, tr(T_CANCEL), on_back, NULL);
    button(root, 164, 188, 148, 44, BUTTON_DANGER, tr(T_SIGN_OUT), on_sign_out, NULL);
}

static void on_update_frequency(lv_event_t *event)
{
    plat_set_update_frequency((int)(intptr_t)lv_event_get_user_data(event));
    ui_back();
}

void page_update_frequency(lv_obj_t *root)
{
    static const uint8_t hours[] = {0, 1, 6, 12, 24, 48, 96};
    char value[64];
    header(root, tr(T_AUTOMATIC));
    lv_obj_t *area = scroll_area(root);
    lv_obj_t *chosen = NULL;
    int y = 0;
    for (size_t i = 0; i < sizeof(hours); i++) {
        bool is_chosen = hours[i] == plat_store()->update.every_h;
        lv_obj_t *obj = choice(area, &y, update_frequency(value, sizeof(value), hours[i]), is_chosen,
                               on_update_frequency, hours[i]);
        chosen = is_chosen ? obj : chosen;
    }
    box(area, 0, y, 1, 4);
    if (chosen != NULL) {
        lv_obj_scroll_to_view(chosen, LV_ANIM_OFF);
    }
}

static void on_alpha(lv_event_t *event)
{
    const update_t *update = &plat_store()->update;
    // A test that says nothing proves nothing. The reports can still be turned off again.
    plat_set_test_versions(!update->alpha, update->health || !update->alpha);
    ui_redraw();
}

static void on_health(lv_event_t *event)
{
    const update_t *update = &plat_store()->update;
    plat_set_test_versions(update->alpha, !update->health);
    ui_redraw();
}

void page_test_versions(lv_obj_t *root)
{
    const update_t *update = &plat_store()->update;
    header(root, tr(T_TEST_VERSIONS));
    switch_card(root, 44, tr(T_TEST_VERSIONS), update->alpha, on_alpha);
    paragraph(root, 16, 100, 288, 2, &font_sm, C_MUTED, tr(T_TEST_VERSIONS_TEXT));
    switch_card(root, 142, tr(T_HEALTH_REPORTS), update->health, on_health);
    paragraph(root, 16, 198, 288, 2, &font_sm, C_MUTED, tr(T_HEALTH_REPORTS_TEXT));
}

static void on_update(lv_event_t *event)
{
    plat_update();
    ui_redraw();
}

void page_updates(lv_obj_t *root)
{
    const update_t *update = &plat_store()->update;
    char value[100];
    header(root, tr(T_UPDATES));
    if (!update->possible) {
        paragraph(root, 16, 56, 288, 3, &font_md, C_MUTED, tr(T_NO_UPDATES_TEXT));
        return;
    }
    lv_obj_set_style_text_align(text(root, 208, 12, 96, 18, &font_sm, C_MUTED, plat_version()), LV_TEXT_ALIGN_RIGHT, 0);
    int y = 40;
    setting(root, &y, ICON_CLOCK, tr(T_AUTOMATIC), update_frequency(value, sizeof(value), update->every_h),
            PAGE_UPDATE_FREQUENCY);
    setting(root, &y, ICON_FLASK_CONICAL, tr(T_TEST_VERSIONS), tr(update->alpha ? T_ON : T_OFF), PAGE_TEST_VERSIONS);
    switch (update->step) {
    case STEP_IDLE:
        snprintf(value, sizeof(value), "%s", update->every_h != 0 ? tr(T_WHEN_UNUSED) : "");
        break;
    case STEP_RUNNING:
        snprintf(value, sizeof(value), "%s", tr(T_LOOKING_FOR_VERSION));
        break;
    case STEP_DONE:
        snprintf(value, sizeof(value), "%s", tr(T_LATEST_VERSION));
        break;
    case STEP_REFUSED:
        snprintf(value, sizeof(value), tr(T_VERSION_REFUSED), update->version);
        break;
    case STEP_NO_ANSWER:
        snprintf(value, sizeof(value), "%s", tr(T_NO_UPDATE_SITE));
        break;
    }
    paragraph(root, 16, y, 288, 2, &font_sm, C_MUTED, value);
    if (update->step != STEP_RUNNING) {
        button(root, 8, 192, 304, 44, BUTTON_MAIN, tr(T_UPDATE_NOW), on_update, NULL);
    }
}

void page_installing(lv_obj_t *root)
{
    const update_t *update = &plat_store()->update;
    uint32_t color = ui_update_color();
    char value[100];
    set_fill(box(root, 0, 0, 320, 8), color);
    set_fill(box(root, 0, 232, 320, 8), color);
    icon_big(root, 128, 24, color, ICON_REFRESH_CW);
    snprintf(value, sizeof(value), tr(T_UPDATING_TO), update->version);
    align_center(text(root, 16, 100, 288, 24, &font_lg, C_FG, value));
    panel(root, 32, 140, 256, 12, C_INPUT);
    panel(root, 32, 140, LV_MAX(12, 256 * update->percent / 100), 12, color);
    snprintf(value, sizeof(value), "%d%%", update->percent);
    align_center(text(root, 16, 160, 288, 20, &font_md, C_FG, value));
    align_center(paragraph(root, 16, 186, 288, 2, &font_sm, C_MUTED, tr(T_KEEP_PLUGGED)));
}

void page_about(lv_obj_t *root)
{
    const store_t *store = plat_store();
    char value[32];
    header(root, tr(T_ABOUT));
    lv_obj_t *area = scroll_area(root);
    lv_obj_t *image = lv_image_create(area);
    lv_image_set_src(image, &logo);
    lv_image_set_pivot(image, 0, 0);
    lv_image_set_scale(image, LV_SCALE_NONE / 2);
    lv_obj_set_pos(image, 16, 8);
    text(area, 76, 10, 0, 24, &font_lg, C_FG, tr(T_SOLIDPING_DISPLAY));
    text(area, 76, 36, 236, 16, &font_sm, C_MUTED, plat_name());
    int y = 64;
    info(area, &y, tr(T_VERSION), plat_version());
    info(area, &y, tr(T_ADDRESS), store->online ? store->address : tr(T_NOT_CONNECTED));
    info(area, &y, tr(T_UPTIME), text_duration(value, sizeof(value), plat_uptime_ms() / 1000));
    snprintf(value, sizeof(value), tr(T_MEGABYTES), plat_free_memory() >> 20, (plat_free_memory() >> 10) % 1024 * 10 / 1024);
    info(area, &y, tr(T_FREE_MEMORY), value);
    info(area, &y, tr(T_SERVER_VERSION), store->server_version);
    box(area, 0, y, 1, 8);
}
