#include "ui.h"

#include <stdio.h>
#include <string.h>

#include "pages.h"

#define TICK_MS 40
#define DURATIONS_MS 15000 // how often the "12 min" of a page are computed again
#define STALE_MS 60000 // the message and the light are yellow
#define LOST_MS 180000 // then violet
#define IDLE_MS 120000
#define IDLE_TYPING_MS 300000
#define DEPTH_MAX 10
#define LED_RED 0xff0000
#define LED_ORANGE 0xff5000
#define LED_YELLOW 0xffb000
#define LED_VIOLET 0x6000ff
#define LED_BLUE 0x0000ff
#define LED_CYAN 0x00ffff
#define LED_WHITE 0xffffff
#define BOUNCE_MS 20 // of the contacts of a button
#define PRESS_MS 1000 // longer is neither a press nor a hold: nothing happens
#define HOLD_MS 5000
#define UPDATE_COLOR_MS 500 // faster is a risk for people with photosensitive epilepsy

typedef struct {
    void (*draw)(lv_obj_t *root);
    bool follows; // drawn again when the store changes
} page_info_t;

#ifdef UI_SMALL
static const page_info_t PAGE[PAGES] = { // ui/small.c. No route leads to the others.
    [PAGE_BOOT] = {page_boot, true},
    [PAGE_OVERVIEW] = {page_overview, true},
    [PAGE_CHECKS] = {page_checks, true},
    [PAGE_INCIDENT] = {page_incident, true},
    [PAGE_ABOUT] = {page_about, true},
    [PAGE_INSTALLING] = {page_installing, true},
    [PAGE_ACCESS_LOST] = {page_access_lost, false},
    [PAGE_HOTSPOT] = {page_hotspot, true},
    [PAGE_APPROVE] = {page_approve, true},
};
#else
static const page_info_t PAGE[PAGES] = {
    [PAGE_BOOT] = {page_boot, true},
    [PAGE_OVERVIEW] = {page_overview, true},
    [PAGE_INCIDENTS] = {page_incidents, true},
    [PAGE_CHECKS] = {page_checks, true},
    [PAGE_SILENT] = {page_silent, true},
    [PAGE_INCIDENT] = {page_incident, true},
    [PAGE_CHECK] = {page_check, true},
    [PAGE_SETTINGS] = {page_settings, true},
    [PAGE_SOUND] = {page_sound, false},
    [PAGE_BRIGHTNESS] = {page_brightness, false},
    [PAGE_LANGUAGE] = {page_language, false},
    [PAGE_WIFI] = {page_wifi, true},
    [PAGE_SOLIDPING] = {page_solidping, true},
    [PAGE_SIGN_OUT] = {page_sign_out, false},
    [PAGE_UPDATES] = {page_updates, true},
    [PAGE_UPDATE_FREQUENCY] = {page_update_frequency, false},
    [PAGE_TEST_VERSIONS] = {page_test_versions, false},
    [PAGE_ABOUT] = {page_about, true},
    [PAGE_REPORT] = {page_report, false},
    [PAGE_REPORT_SENT] = {page_report_sent, true},
    [PAGE_INSTALLING] = {page_installing, true},
    [PAGE_ACCESS_LOST] = {page_access_lost, false},
    [PAGE_NETWORKS] = {page_networks, true},
    [PAGE_SETUP_LANGUAGE] = {page_language, false},
    [PAGE_NETWORK_NAME] = {page_network_name, false},
    [PAGE_PASSWORD] = {page_password, false},
    [PAGE_JOINING] = {page_joining, true},
    [PAGE_SERVER] = {page_server, false},
    [PAGE_SERVER_ADDRESS] = {page_server_address, false},
    [PAGE_SERVER_CHECK] = {page_server_check, true},
    [PAGE_APPROVE] = {page_approve, true},
};
#endif

typedef struct {
    page_t page;
    char uid[UID_SIZE];
    int scroll;
} place_t;

prefs_t ui_prefs;

static place_t s_places[DEPTH_MAX]; // the last one is on screen
static int s_depth;
static bool s_moved; // s_places changed, the screen did not yet
static lv_timer_t *s_tick;
static bool s_dirty;
static bool s_now; // draw without waiting for the finger to be away for a while
static unsigned s_seen; // version of the store on screen
static bool s_was_stale;
static bool s_was_lost;
static int64_t s_drawn_ms;
static int64_t s_entered_ms; // when the page was opened
static int64_t s_busy_until_ms;

static lv_obj_t *s_scroll;
static struct {
    lv_obj_t *obj;
    char uid[UID_SIZE];
} s_rows[LISTED_MAX * 3];
static int s_rows_count;

static int64_t s_save_at_ms;
static int s_try;
static int64_t s_try_until_ms;
static int s_backlight = -1;
static uint32_t s_led;

page_t ui_page(void)
{
    return s_places[s_depth].page;
}

const char *ui_uid(void)
{
    return s_places[s_depth].uid;
}

bool ui_has_back(void)
{
    return s_depth > 0;
}

void ui_redraw(void)
{
    s_now = true;
}

static void moved(void)
{
    s_moved = true;
    lv_timer_ready(s_tick); // until it is drawn, a finger touches the page before
}

static void place(int depth, page_t page, const char *uid)
{
    s_depth = depth;
    s_places[depth] = (place_t){.page = page};
    lv_strlcpy(s_places[depth].uid, uid != NULL ? uid : "", UID_SIZE);
    moved();
}

static void remember_scroll(void)
{
    if (s_scroll != NULL && !s_moved) {
        s_places[s_depth].scroll = lv_obj_get_scroll_y(s_scroll);
    }
}

void ui_open(page_t page, const char *uid)
{
    remember_scroll();
    place(LV_MIN(s_depth + 1, DEPTH_MAX - 1), page, uid);
}

void ui_replace(page_t page)
{
    place(s_depth, page, NULL);
}

void ui_back(void)
{
    if (s_depth > 0) {
        s_depth--;
        moved();
    }
}

void ui_back_to(page_t page)
{
    while (s_depth > 0 && ui_page() != page) {
        s_depth--;
    }
    if (ui_page() != page) {
        place(0, page, NULL);
    }
    moved();
}

void ui_home(page_t page)
{
    place(0, page, NULL);
}

int64_t ui_page_age_ms(void)
{
    return plat_uptime_ms() - s_entered_ms;
}

void on_back(lv_event_t *event)
{
    ui_back();
}

void on_open(lv_event_t *event)
{
    ui_open((page_t)(intptr_t)lv_event_get_user_data(event), NULL);
}

void ui_prefs_changed(void)
{
    s_save_at_ms = plat_uptime_ms() + 1000;
}

void ui_try_brightness(int percent)
{
    if (percent > 0) {
        s_try = percent;
        s_try_until_ms = INT64_MAX;
    } else {
        s_try_until_ms = plat_uptime_ms() + 1500;
    }
}

bool ui_stale(void)
{
    const store_t *store = plat_store();
    return store->loaded && plat_uptime_ms() - store->heard_ms >= STALE_MS;
}

bool ui_lost(void)
{
    return ui_stale() && plat_uptime_ms() - plat_store()->heard_ms >= LOST_MS;
}

char *ui_age(char *out, size_t size)
{
    return text_duration(out, size, (plat_uptime_ms() - plat_store()->heard_ms) / 1000);
}

char *ui_since(char *out, size_t size, int64_t time)
{
    return text_duration(out, size, plat_time() - time);
}

lv_obj_t *header(lv_obj_t *root, const char *title)
{
    if (ui_has_back()) {
        icon(root, 14, 10, C_FG, ICON_CHEVRON_LEFT);
        hit_area(root, 0, 0, 56, HEADER, on_back, NULL);
        return text(root, 44, 8, 216, 24, &font_lg, C_FG, title);
    }
    return text(root, 16, 8, 224, 24, &font_lg, C_FG, title);
}

lv_obj_t *scroll_area(lv_obj_t *root)
{
    int height = 240 - CONTENT_Y - (ui_stale() ? 28 : 0);
    s_scroll = box(root, 0, CONTENT_Y, 320, height);
    lv_obj_set_clickable(s_scroll, true);
    lv_obj_set_scrollable(s_scroll, true);
    lv_obj_set_scroll_dir(s_scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_scroll, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(s_scroll, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_scroll, lv_color_hex(C_INPUT), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_scroll, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(s_scroll, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_right(s_scroll, 2, LV_PART_SCROLLBAR);
    return s_scroll;
}

void scroll_row(lv_obj_t *row, const char *uid)
{
    if (s_rows_count < (int)(sizeof(s_rows) / sizeof(s_rows[0]))) {
        s_rows[s_rows_count].obj = row;
        lv_strlcpy(s_rows[s_rows_count].uid, uid, UID_SIZE);
        s_rows_count++;
    }
}

const char *scroll_row_uid(lv_obj_t *row)
{
    for (int i = 0; i < s_rows_count; i++) {
        if (s_rows[i].obj == row) {
            return s_rows[i].uid;
        }
    }
    return "";
}

void stale_strip(lv_obj_t *root)
{
    if (!ui_stale()) {
        return;
    }
    lv_obj_t *strip = box(root, 0, 212, 320, 28);
    uint32_t color = ui_lost() ? C_LOST : C_WARN;
    set_fill(strip, ui_lost() ? C_LOST_TINT : C_WARN_TINT);
    icon(strip, 12, 4, color, plat_store()->online ? ICON_CLOUD_OFF : ICON_WIFI_OFF);
    char age[24];
    char value[64];
    snprintf(value, sizeof(value), tr(T_DATA_OLD), ui_age(age, sizeof(age)));
    text(strip, 40, 0, 264, 28, &font_sm, color, value);
}

// The first row in view, which must not move when rows come and go above it.
static int find_anchor(char *uid)
{
    int top = lv_obj_get_scroll_y(s_scroll);
    for (int i = 0; i < s_rows_count; i++) {
        lv_obj_t *row = s_rows[i].obj;
        if (lv_obj_get_y(row) + lv_obj_get_height(row) > top) {
            memcpy(uid, s_rows[i].uid, UID_SIZE);
            return top - lv_obj_get_y(row);
        }
    }
    uid[0] = '\0';
    return 0;
}

static void draw(void)
{
    static char anchor[UID_SIZE];
    anchor[0] = '\0';
    int offset = 0;
    int scroll = s_places[s_depth].scroll;
    if (!s_moved && s_scroll != NULL) {
        scroll = lv_obj_get_scroll_y(s_scroll);
        offset = scroll > 0 ? find_anchor(anchor) : 0;
    }

    lv_obj_t *root = lv_screen_active();
    lv_obj_clean(root);
    s_scroll = NULL;
    s_rows_count = 0;
    s_moved = s_dirty = s_now = false;
    s_drawn_ms = plat_uptime_ms();
    s_was_stale = ui_stale();
    s_was_lost = ui_lost();
    PAGE[ui_page()].draw(root);
    // LVGL places the new objects at the next refresh. A finger read before that would fall through them.
    lv_obj_update_layout(root);

    if (s_scroll == NULL || scroll <= 0) {
        return;
    }
    for (int i = 0; i < s_rows_count && anchor[0] != '\0'; i++) {
        if (strcmp(s_rows[i].uid, anchor) == 0) {
            scroll = lv_obj_get_y(s_rows[i].obj) + offset;
            break;
        }
    }
    int most = lv_obj_get_scroll_y(s_scroll) + lv_obj_get_scroll_bottom(s_scroll);
    lv_obj_scroll_to_y(s_scroll, LV_MIN(scroll, LV_MAX(most, 0)), LV_ANIM_OFF);
}

static bool is_report(page_t page)
{
    return page == PAGE_REPORT || page == PAGE_REPORT_SENT;
}

// Leaves the pages that no longer make sense.
static void route(const store_t *store)
{
    page_t page = ui_page();
    if (store->update.installing) {
        if (page != PAGE_INSTALLING) {
            ui_home(PAGE_INSTALLING);
        }
    } else if (page == PAGE_INSTALLING) { // it failed
        ui_home(PAGE_BOOT);
        if (store->signed_in && store->loaded) {
            ui_home(PAGE_OVERVIEW);
#ifndef UI_SMALL
            ui_open(PAGE_SETTINGS, NULL);
            ui_open(PAGE_UPDATES, NULL);
#endif
        }
#ifdef UI_SMALL
    } else if (store->hotspot) {
        if (page != PAGE_HOTSPOT) {
            ui_home(PAGE_HOTSPOT);
        }
    } else if (page == PAGE_HOTSPOT) {
        ui_home(PAGE_BOOT);
#endif
    } else if (store->access_lost && page < PAGE_ACCESS_LOST && !is_report(page)) { // it can be reported too
        ui_home(PAGE_ACCESS_LOST);
    } else if (page == PAGE_BOOT) {
        if (store->signed_in && store->loaded) {
            ui_home(PAGE_OVERVIEW);
#ifdef UI_SMALL
        } else if (!store->signed_in && store->online) {
            ui_home(PAGE_APPROVE);
        }
#else
        } else if (store->ssid[0] == '\0') {
            ui_home(PAGE_SETUP_LANGUAGE);
        } else if (!store->signed_in && store->online) {
            ui_home(PAGE_NETWORKS);
            ui_open(PAGE_SERVER, NULL);
        }
#endif
    }
}

static void go_home_when_idle(const store_t *store)
{
    page_t page = ui_page();
    // A report is dropped also on a display that is not signed in: back to where it was made from.
    if (is_report(page) && !(store->signed_in && store->loaded)) {
        if (lv_display_get_inactive_time(NULL) >= IDLE_MS) {
            ui_back();
        }
        return;
    }
    if (!store->signed_in || page == PAGE_BOOT || page == PAGE_OVERVIEW || page == PAGE_INSTALLING ||
        page == PAGE_ACCESS_LOST || page == PAGE_HOTSPOT) {
        return;
    }
    if (lv_display_get_inactive_time(NULL) >= (page >= PAGE_NETWORKS ? IDLE_TYPING_MS : IDLE_MS)) {
        ui_home(store->loaded ? PAGE_OVERVIEW : PAGE_BOOT);
    }
}

static bool is_touched(void)
{
    for (lv_indev_t *indev = lv_indev_get_next(NULL); indev != NULL; indev = lv_indev_get_next(indev)) {
        if (lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED || lv_indev_get_scroll_obj(indev) != NULL) {
            return true;
        }
    }
    return false;
}

// The connection is lost, and nobody is busy with it: an update, a refused access and the setup have their own pages.
static bool is_cut_off(const store_t *store)
{
    return ui_stale() && !store->access_lost && ui_page() < PAGE_INSTALLING;
}

// Once for each loss, whatever the pages opened meanwhile.
static void sound_cut_off(const store_t *store)
{
    static bool told;
    if (!ui_stale()) {
        told = false;
    } else if (!told && is_cut_off(store)) {
        told = true;
        if (ui_prefs.sound) {
            plat_play(SOUND_LOST, ui_prefs.volume);
        }
    }
}

static void drive_backlight(const store_t *store, int64_t now)
{
    bool incident = store->loaded && store->board.incidents_total > 0;
    int percent = incident || is_cut_off(store) ? ui_prefs.brightness_incident : ui_prefs.brightness;
    int ramp = 400;
    if (now < s_try_until_ms) {
        percent = s_try;
        ramp = 0;
    } else if (alert_dim() != 100) {
        percent = percent * alert_dim() / 100;
        ramp = 100;
    }
    if (percent != s_backlight) {
        s_backlight = percent;
        plat_backlight(percent, ramp);
    }
}

static uint32_t scaled(uint32_t rgb, int percent)
{
    return ((rgb >> 16 & 0xff) * percent / 100) << 16 | ((rgb >> 8 & 0xff) * percent / 100) << 8 |
           (rgb & 0xff) * percent / 100;
}

// What the board calls for, at full power: the worst of the incidents that wait for someone, otherwise a quarter
// of the worst of everything else.
static uint32_t board_led(const board_t *board)
{
    bool waiting = false;
    for (int i = 0; i < board->incidents_count; i++) {
        waiting |= board->incidents[i].acknowledged == 0;
    }
    bool red = !waiting && board->checks[CHECK_DOWN] > 0;
    bool orange = !waiting && board->checks[CHECK_DEGRADED] > 0;
    for (int i = 0; i < board->incidents_count; i++) {
        if (!waiting || board->incidents[i].acknowledged == 0) {
            bool is_red = incident_look(&board->incidents[i])->color == C_DOWN;
            red |= is_red;
            orange |= !is_red;
        }
    }
    return scaled(red ? LED_RED : orange ? LED_ORANGE : 0, waiting ? 100 : 25);
}

static int update_phase(int64_t now)
{
    return now / UPDATE_COLOR_MS % 3;
}

uint32_t ui_update_color(void)
{
    static const uint32_t colors[] = {LED_BLUE, LED_CYAN, LED_WHITE};
    return colors[update_phase(plat_uptime_ms())];
}

static void drive_led(const store_t *store, int64_t now)
{
    uint32_t color = 0;
    bool lit = now / 1000 % 4 == 0;
    if (ui_page() == PAGE_INSTALLING && !alert_is_open()) {
        color = ui_update_color();
    } else if (ui_page() == PAGE_BOOT) { // switched on while the server does not answer
        color = store->signed_in && ui_page_age_ms() >= LOST_MS && lit ? LED_VIOLET : 0;
    } else if (ui_page() >= PAGE_NETWORKS) {
        color = 0;
    } else if (store->access_lost || ui_lost()) {
        color = lit ? LED_VIOLET : 0;
    } else if (ui_stale()) {
        color = lit ? LED_YELLOW : 0;
    } else if (alert_is_open()) {
        int wave = LV_ABS((int)(now % 1000) - 500); // 500 to 0 to 500
        color = scaled(alert_color() == C_DOWN ? LED_RED : LED_ORANGE, 10 + 90 * wave / 500);
    } else {
        color = board_led(&store->board);
    }
    color = scaled(color, s_backlight);
    if (color != s_led) {
        s_led = color;
        plat_led(color);
    }
}

// Starts what the new page needs, and stops what the one before it needed.
static void enter(void)
{
    static page_t before = PAGE_BOOT;
    page_t page = ui_page();
    s_entered_ms = plat_uptime_ms();
    plat_open_check(page == PAGE_CHECK ? ui_uid() : NULL);
    if (page == PAGE_NETWORKS) {
        plat_scan();
    } else if (page == PAGE_APPROVE) {
        plat_ask_access();
    }
    if (before == PAGE_APPROVE && page != PAGE_APPROVE) {
        plat_ask_access_cancel();
    }
    before = page;
}

static void tick(lv_timer_t *timer)
{
    const store_t *store = plat_store();
    int64_t now = plat_uptime_ms();
    bool touched = is_touched();
    if (touched) {
        s_busy_until_ms = now + 500;
    }

    if (store->version != s_seen) {
        s_seen = store->version;
        s_dirty |= PAGE[ui_page()].follows;
        if (!store->signed_in) {
            alert_reset();
        } else if (store->loaded) {
            alert_board(&store->board);
        }
    }
    s_dirty |= PAGE[ui_page()].follows && (now - s_drawn_ms >= DURATIONS_MS || ui_stale() != s_was_stale || ui_lost() != s_was_lost);
    if (ui_page() == PAGE_INSTALLING && update_phase(now) != update_phase(s_drawn_ms)) {
        s_now = true;
    }
    alert_tick();
    route(store);
    go_home_when_idle(store);

    if (((s_moved || s_now) && !touched) || (s_dirty && now >= s_busy_until_ms)) {
        if (s_moved) {
            enter();
            s_busy_until_ms = 0; // nothing of the new page is under the finger yet: what it waits for shows at once
        }
        draw();
    }
    overview_tick();
    sound_cut_off(store);
    drive_backlight(store, now);
    drive_led(store, now);
    if (s_save_at_ms != 0 && now >= s_save_at_ms) {
        s_save_at_ms = 0;
        plat_save_prefs(&ui_prefs);
    }
}

const prefs_t *ui_get_prefs(void)
{
    return &ui_prefs;
}

void ui_set_prefs(const prefs_t *prefs)
{
    ui_prefs = *prefs;
    lang_set(ui_prefs.language);
    ui_redraw();
    lv_obj_invalidate(lv_screen_active()); // the picture may be upside down now
}

#ifdef UI_SMALL
void ui_button(bool down)
{
    static int64_t since; // 0: up, or already served
    static bool before;
    int64_t now = plat_uptime_ms();
    if (down) {
        lv_display_trigger_activity(lv_display_get_default());
    }
    if (down && !before) {
        since = now;
    } else if (down && since != 0 && now - since >= HOLD_MS) {
        since = 0;
        alert_dismiss();
        plat_open_setup();
    } else if (!down && before && since != 0 && now - since >= BOUNCE_MS && now - since < PRESS_MS) {
        if (alert_is_open()) {
            alert_dismiss();
        } else {
            next_page();
        }
    }
    before = down;
}
#endif

void ui_restart(void)
{
    alert_reset();
    ui_home(PAGE_BOOT);
}

void ui_init(const prefs_t *prefs)
{
    ui_prefs = *prefs;
    if (ui_prefs.language >= LANGUAGES) { // saved by a newer firmware
        ui_prefs.language = LANG_ENGLISH;
    }
    lang_set(ui_prefs.language);
    lv_obj_t *screen = lv_screen_active();
    set_fill(screen, C_BG);
    lv_obj_set_scrollable(screen, false);
    s_tick = lv_timer_create(tick, TICK_MS, NULL);
    ui_home(PAGE_BOOT);
    s_seen = plat_store()->version - 1;
}
