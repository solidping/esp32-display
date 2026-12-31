// The alert that covers the screen when an incident opens, and the banner that replaces it when someone is
// using the display.
#include <stdio.h>
#include <string.h>

#include "pages.h"

#define FULL_MS 60000
#define BANNER_MS 10000
#define RESOLVED_MS 10000
#define TOUCHED_MS 15000 // a touch as recent as this: do not cover what the person looks at
#ifdef UI_SMALL
#define HEIGHT 172
#else
#define HEIGHT 240
#endif
#define DEAF_MS 600      // a finger on its way must not press a button that has just appeared
#define SILENCE_MS 30000 // between two sounds
#define BLINK_MS 800

typedef enum { CLOSED, BANNER, FULL, RESOLVED } state_t;

static BIG ring_t s_ring;
static BIG news_t s_news;
static BIG news_t s_fresh;
static state_t s_state;
static state_t s_drawn; // CLOSED when the screen is to be drawn again
static lv_obj_t *s_root;
static int64_t s_opened_ms;
static int64_t s_close_ms;
static int64_t s_sound_ms = -SILENCE_MS;

bool alert_is_open(void)
{
    return s_state != CLOSED;
}

bool alert_is_full(void)
{
    return s_state == FULL || s_state == RESOLVED;
}

static bool is_red(void)
{
    for (int i = 0; i < s_news.count; i++) {
        if (incident_look(&s_news.list[i])->color == C_DOWN) {
            return true;
        }
    }
    return false;
}

uint32_t alert_color(void)
{
    return s_state == RESOLVED ? C_OK : is_red() ? C_DOWN : C_DEGRADED;
}

int alert_dim(void)
{
    int64_t age = plat_uptime_ms() - s_opened_ms;
    return s_state == FULL && age < BLINK_MS && age / (BLINK_MS / 4) % 2 == 0 ? 40 : 100;
}

void alert_reset(void)
{
    s_ring.known = false;
    s_ring.highest = 0;
    s_state = CLOSED;
}

void alert_dismiss(void)
{
    s_state = CLOSED;
}

static void open_alert(void)
{
    int64_t now = plat_uptime_ms();
    page_t page = ui_page();
    if (s_state == CLOSED || s_state == RESOLVED) {
        bool busy = lv_display_get_inactive_time(NULL) < TOUCHED_MS || page >= PAGE_ACCESS_LOST || page == PAGE_BOOT ||
                    page == PAGE_SIGN_OUT ||
                    page == PAGE_REPORT || page == PAGE_REPORT_SENT;
        s_state = busy ? BANNER : FULL;
        s_opened_ms = now;
    }
    s_close_ms = now + (s_state == FULL ? FULL_MS : BANNER_MS);
    if (ui_prefs.sound && now - s_sound_ms >= SILENCE_MS) {
        s_sound_ms = now;
        plat_play(is_red() ? SOUND_RED : SOUND_ORANGE, ui_prefs.volume);
    }
}

static void add_fresh(void)
{
    int kept = LV_MIN(s_news.count, LISTED_MAX - s_fresh.count);
    memmove(&s_news.list[s_fresh.count], s_news.list, kept * sizeof(incident_t));
    memcpy(s_news.list, s_fresh.list, s_fresh.count * sizeof(incident_t));
    s_news.reopened = s_fresh.reopened && (kept == 0 || s_news.reopened);
    s_news.count = kept + s_fresh.count;
}

void alert_board(const board_t *board)
{
    static BIG incident_t resolved;
    bool any_resolved = false;
    if (s_state == BANNER || s_state == FULL) {
        any_resolved = ring_refresh(&s_news, board, &resolved);
    } else {
        s_news.count = 0;
    }
    if (ring_update(&s_ring, board, &s_fresh) > 0) {
        add_fresh();
        open_alert();
    } else if (s_state == FULL && s_news.count == 0 && any_resolved) {
        s_state = RESOLVED;
        s_news.count = 1;
        s_news.list[0] = resolved;
        s_close_ms = plat_uptime_ms() + RESOLVED_MS;
    } else if (s_state == BANNER || s_state == FULL) {
        s_state = s_news.count > 0 ? s_state : CLOSED;
    }
    s_drawn = CLOSED;
}

#ifndef UI_SMALL
static bool is_deaf(void)
{
    return plat_uptime_ms() - s_opened_ms < DEAF_MS;
}

static void on_dismiss(lv_event_t *event)
{
    if (!is_deaf()) {
        s_state = CLOSED;
    }
}

static void on_details(lv_event_t *event)
{
    if (is_deaf()) {
        return;
    }
    bool keyboard = s_state == BANNER && ui_page() >= PAGE_NETWORKS;
    if (!keyboard && ui_page() != PAGE_ACCESS_LOST) {
        ui_home(PAGE_OVERVIEW);
        if (s_news.count == 1) {
            ui_open(PAGE_INCIDENT, s_news.list[0].uid);
        } else {
            ui_open(PAGE_INCIDENTS, NULL);
        }
    }
    s_state = CLOSED;
}
#endif

static void title(char *out, size_t size)
{
    tr_count(out, size, s_news.reopened ? T_REOPENED_INCIDENTS : T_NEW_INCIDENTS, s_news.count);
}

static void one_incident(uint32_t color)
{
    const incident_t *incident = &s_news.list[0];
    const look_t *look = incident_look(incident);
    char line[128];
    lv_point_t size;
    lv_text_get_size(&size, incident->name, &font_xl, 0, 0, 288, LV_TEXT_FLAG_NONE);
    if (size.y <= 2 * lv_font_get_line_height(&font_xl)) {
        paragraph(s_root, 16, HEIGHT == 240 ? 44 : 38, 288, 2, &font_xl, color, incident->name);
    } else {
        paragraph(s_root, 16, HEIGHT == 240 ? 44 : 38, 288, HEIGHT == 240 ? 3 : 2, &font_lg, color, incident->name);
    }
    snprintf(line, sizeof(line), "%s%s%s · #%d", tr(look->word), incident->region[0] != '\0' ? " · " : "", incident->region,
             incident->number);
    int y = HEIGHT == 240 ? 120 : 112;
    icon(s_root, 16, y, color, look->icon);
    text(s_root, 44, y, 260, 20, &font_md, color, line);
    paragraph(s_root, 16, y + (HEIGHT == 240 ? 26 : 22), 288, 2, &font_sm, color, incident->reason);
}

static void several_incidents(uint32_t color)
{
    for (int i = 0; i < s_news.count && i < 4; i++) {
        int y = 48 + i * 32;
        if (i == 3 && s_news.count > 4) {
            char value[32];
            snprintf(value, sizeof(value), tr(T_AND_N_MORE), s_news.count - 3);
            text(s_root, 44, y, 260, 20, &font_md, color, value);
            return;
        }
        icon(s_root, 16, y, color, incident_look(&s_news.list[i])->icon);
        text(s_root, 44, y, 260, 20, &font_md, color, s_news.list[i].name);
    }
}

static void draw_full(void)
{
    bool resolved = s_state == RESOLVED;
    uint32_t color = resolved ? C_FG : is_red() ? C_WHITE : C_BG;
    s_root = box(lv_layer_top(), 0, 0, 320, HEIGHT);
    lv_obj_set_clickable(s_root, true); // nothing goes through
    set_fill(s_root, resolved ? C_PANEL : is_red() ? C_DOWN_FILL : C_DEGRADED);

    char value[64];
    title(value, sizeof(value));
    icon(s_root, 16, 10, resolved ? C_OK : color, resolved ? ICON_CIRCLE_CHECK : ICON_BELL_RING);
    text(s_root, 44, 8, 196, 24, &font_lg, color, resolved ? tr(T_RESOLVED) : value);
    if (s_news.count == 1) {
        one_incident(color);
    } else {
        several_incidents(color);
    }

#ifndef UI_SMALL
    lv_obj_t *dismiss = panel(s_root, 8, 188, resolved ? 304 : 148, 44, resolved ? C_INPUT : C_BG);
    lv_obj_center(text(dismiss, 0, 0, 0, 20, &font_md, color, tr(T_DISMISS)));
    on_click(dismiss, on_dismiss, NULL);
    if (resolved) {
        return;
    }
    lv_obj_set_style_bg_opa(dismiss, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(dismiss, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(dismiss, 1, 0);
    lv_obj_set_style_border_color(dismiss, lv_color_hex(color), 0);
    lv_obj_t *details = panel(s_root, 164, 188, 148, 44, color);
    lv_obj_set_style_bg_opa(details, LV_OPA_80, LV_STATE_PRESSED);
    lv_obj_center(text(details, 0, 0, 0, 20, &font_md, is_red() ? C_BG : C_FG,
                       tr(s_news.count == 1 ? T_DETAILS : T_VIEW_ALL)));
    on_click(details, on_details, NULL);
#endif
}

static void draw_banner(void)
{
    uint32_t color = is_red() ? C_WHITE : C_BG;
    s_root = box(lv_layer_top(), 0, 0, 320, 44);
    set_fill(s_root, is_red() ? C_DOWN_FILL : C_DEGRADED);
#ifndef UI_SMALL
    on_click(s_root, on_details, NULL);
#endif
    char value[NAME_SIZE + 32];
    title(value, sizeof(value));
    if (s_news.count == 1) {
        size_t len = strlen(value);
        snprintf(value + len, sizeof(value) - len, ": %s", s_news.list[0].name);
    }
    icon(s_root, 14, 12, color, ICON_BELL_RING);
#ifdef UI_SMALL
    text(s_root, 44, 12, 264, 20, &font_md, color, value);
#else
    text(s_root, 44, 12, 196, 20, &font_md, color, value);
    icon(s_root, 286, 12, color, ICON_X);
    hit_area(s_root, 272, 0, 48, 44, on_dismiss, NULL);
#endif
}

void alert_tick(void)
{
    if (s_state != CLOSED && plat_uptime_ms() >= s_close_ms) {
        s_state = CLOSED;
    }
    if (s_state == s_drawn && (s_state != CLOSED || s_root == NULL)) {
        return;
    }
    if (s_root != NULL) {
        lv_obj_delete(s_root);
        s_root = NULL;
    }
    s_drawn = s_state;
    if (s_state == BANNER) {
        draw_banner();
    } else if (s_state != CLOSED) {
        draw_full();
    }
}
