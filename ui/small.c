// The pages of a display of 320x172 with one button and no touch: what matters fits without scrolling, and each press
// shows the next page (docs/ui.md).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pages.h"
#include "summary.h"

#define WIDTH 320
#define HEIGHT 172
#define BAR 28    // the line at the top
#define ROW 40
#define ROWS 3    // of a list, on one page
#define PAPER 148 // around a QR code

// The pages, in the order of the button

typedef struct {
    page_t page;
    char uid[UID_SIZE];
} stop_t;

#define STOPS_MAX (2 + LISTED_MAX + 3 * (LISTED_MAX / ROWS + 1))

static int add_list(stop_t *stops, int count, char list, int rows)
{
    for (int first = 0; first < rows; first += ROWS) {
        stops[count].page = PAGE_CHECKS;
        snprintf(stops[count++].uid, UID_SIZE, "%c%d", list, first);
    }
    return count;
}

static int list_stops(stop_t *stops)
{
    const board_t *board = &plat_store()->board;
    int count = 0;
    stops[count++] = (stop_t){.page = PAGE_OVERVIEW};
    for (int i = 0; i < board->incidents_count; i++) {
        stops[count].page = PAGE_INCIDENT;
        lv_strlcpy(stops[count++].uid, board->incidents[i].uid, UID_SIZE);
    }
    count = add_list(stops, count, 'f', board->failing_count);
    count = add_list(stops, count, 's', board->silent_count);
    count = add_list(stops, count, 'o', board->others_count);
    stops[count++] = (stop_t){.page = PAGE_ABOUT};
    return count;
}

// Which of the stops is on screen. The count when it is none of them any more.
static int find_stop(const stop_t *stops, int count)
{
    int i = 0;
    while (i < count && (stops[i].page != ui_page() || strcmp(stops[i].uid, ui_uid()) != 0)) {
        i++;
    }
    return i;
}

void next_page(void)
{
    static stop_t stops[STOPS_MAX];
    page_t page = ui_page();
    if (page == PAGE_APPROVE) {
        step_t step = plat_store()->approval;
        if (step == STEP_REFUSED || step == STEP_NO_ANSWER) {
            plat_ask_access();
            ui_redraw();
        }
        return;
    }
    if (page == PAGE_ACCESS_LOST) {
        ui_home(PAGE_APPROVE);
        return;
    }
    if (page == PAGE_BOOT || page >= PAGE_INSTALLING) {
        return;
    }
    int count = list_stops(stops);
    int next = find_stop(stops, count) + 1;
    ui_home(PAGE_OVERVIEW);
    if (next < count) { // after the last one, the overview
        ui_open(stops[next].page, stops[next].uid);
    }
}

// Parts

// A title, or how old the data is, and where the page is among the others.
static void bar(lv_obj_t *root, const char *title)
{
    static stop_t stops[STOPS_MAX];
    char value[128];
    char age[24];
    const store_t *store = plat_store();
    bool stale = ui_stale();
    uint32_t alarm = ui_lost() ? C_LOST : C_WARN;
    int count = list_stops(stops);
    int here = find_stop(stops, count);
    int width = 296;
    if (here < count) {
        snprintf(value, sizeof(value), "%d/%d", here + 1, count);
        width -= text_width(&font_sm, value) + 8;
    }
    if (stale) {
        set_fill(box(root, 0, 0, WIDTH, BAR - 2), ui_lost() ? C_LOST_TINT : C_WARN_TINT);
    }
    if (here < count) {
        text(root, 12 + width + 8, 4, 0, 18, &font_sm, stale ? alarm : C_MUTED, value);
    }
    if (stale) {
        icon(root, 12, 3, alarm, store->online ? ICON_CLOUD_OFF : ICON_WIFI_OFF);
        snprintf(value, sizeof(value), tr(T_CAUSE_OLD), tr(store->online ? T_NO_SERVER : T_NO_WIFI), ui_age(age, sizeof(age)));
        text(root, 40, 4, width - 28, 18, &font_sm, alarm, value);
    } else if (title != NULL) {
        text(root, 12, 3, width, 20, &font_md, C_FG, title);
    } else {
        static const text_id_t words[] = {T_RECONNECTING, T_LIVE, T_EVERY_30_S};
        static const uint32_t dots[] = {C_WARN, C_OK, C_MUTED};
        lv_obj_t *dot = panel(root, 12, 9, 8, 8, dots[store->link]);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        snprintf(value, sizeof(value), "%s · %s", tr(words[store->link]), store->org_name);
        text(root, 26, 4, width - 14, 18, &font_sm, store->link == LINK_DOWN ? C_WARN : C_MUTED, value);
    }
}

// One icon or a spinner, a title, and a text of 4 lines at most.
static void notice(lv_obj_t *root, const char *symbol, const char *title, const char *details, const char *hint)
{
    if (symbol != NULL) {
        icon_big(root, 16, 24, C_MUTED, symbol);
    } else {
        spinner(root, 28, 36, 40);
    }
    lv_obj_t *name = paragraph(root, 96, 14, 212, 2, &font_lg, C_FG, title);
    paragraph(root, 96, 20 + lv_obj_get_style_height(name, 0), 212, 4, &font_sm, C_MUTED, details);
    if (hint != NULL) {
        align_center(paragraph(root, 12, 148, 296, 1, &font_sm, C_FG, hint));
    }
}

static void qr_code(lv_obj_t *root, const char *value)
{
    lv_obj_t *paper = panel(root, 12, 12, PAPER, PAPER, C_WHITE);
    lv_obj_set_style_radius(paper, 4, 0);
    lv_obj_t *qr = lv_qrcode_create(paper);
    lv_qrcode_set_size(qr, PAPER - 12);
    lv_qrcode_set_dark_color(qr, lv_color_hex(C_BG));
    lv_qrcode_set_light_color(qr, lv_color_hex(C_WHITE));
    lv_qrcode_update(qr, value, strlen(value));
    lv_obj_center(qr);
}

// Overview

void overview_tick(void)
{
}

static void worst(lv_obj_t *root, const summary_t *summary, bool stale)
{
    const look_t *look = summary->look;
    bool solid = summary->solid && !stale;
    lv_obj_t *obj = panel(root, 8, BAR, 304, 108, stale ? C_PANEL : solid ? look->fill : look->tint);
    uint32_t number = stale ? C_MUTED : solid ? look->on_fill : look->color;
    uint32_t color = solid ? look->on_fill : C_FG;
    uint32_t quiet = solid ? look->on_fill : C_MUTED;
    char value[128];
    text_count(value, sizeof(value), summary->count);
    text(obj, 12, 2, 0, 56, &font_num, number, value);
    int x = 12 + text_width(&font_num, value) + 12;
    int width = 296 - x;
    bool fits = summary->count < 100 && text_width(&font_lg, summary->label) <= width;
    text(obj, x, 6, width, 24, &font_lg, color, fits ? summary->label : summary->short_label);
    snprintf(value, sizeof(value), "%s%s", summary->second, summary->more);
    text(obj, x, 32, width, 18, &font_sm, quiet, text_width(&font_sm, value) <= width ? value : summary->second);
    icon(obj, 12, 61, stale ? C_MUTED : solid ? look->on_fill : summary->row->color, summary->row->icon);
    text(obj, 40, 59, 252, 24, &font_lg, color, summary->name);
    text(obj, 40, 84, 252, 18, &font_sm, quiet, summary->line);
}

// The other count, in one line at the bottom.
static void second_line(lv_obj_t *root, const summary_t *summary, bool stale)
{
    char count[8];
    char value[128];
    bool any = summary->count > 0;
    snprintf(value, sizeof(value), "%s %s%s", text_count(count, sizeof(count), summary->count), summary->label,
             any ? summary->more : "");
    if (any && !stale) {
        icon(root, 20, 143, summary->look->color, summary->look->icon);
    } else {
        icon(root, 20, 143, C_MUTED, stale ? ICON_CLOCK : ICON_CIRCLE_CHECK);
    }
    bool small = text_width(&font_md, value) > 256;
    text(root, 48, small ? 145 : 143, 256, 20, small ? &font_sm : &font_md, any && !stale ? C_FG : C_MUTED, value);
}

static void hero(lv_obj_t *root, const board_t *board, bool stale)
{
    char line[160];
    char more[40];
    char age[24];
    bool empty = checks_total(board) == 0;
    bool lost = ui_lost();
    bool clear = !empty && !stale;
    panel(root, 8, BAR, 304, HEIGHT - BAR - 8, clear ? C_OK_TINT : lost ? C_LOST_TINT : C_PANEL);
    if (stale) {
        icon_big(root, 24, 64, lost ? C_LOST : C_MUTED, plat_store()->online ? ICON_CLOUD_OFF : ICON_WIFI_OFF);
        text(root, 104, 42, 200, 34, &font_xl, lost ? C_LOST : C_FG, tr(T_NOT_LIVE));
        int length = snprintf(line, sizeof(line), tr(T_LAST_UPDATE), ui_age(age, sizeof(age)));
        if (!empty && board->checks[CHECK_NO_DATA] == 0) {
            snprintf(line + length, sizeof(line) - length, " %s", tr(T_WAS_CLEAR));
        }
        paragraph(root, 104, 82, 200, 4, &font_sm, C_MUTED, line);
        return;
    }
    icon_big(root, 24, 64, clear ? C_OK : C_MUTED, clear ? ICON_CIRCLE_CHECK : ICON_CIRCLE_DASHED);
    if (empty) {
        text(root, 104, 58, 200, 34, &font_xl, C_FG, tr(T_NO_CHECKS));
        text(root, 104, 98, 200, 18, &font_sm, C_MUTED, tr(T_ADD_A_CHECK));
        return;
    }
    text(root, 104, 44, 200, 34, &font_xl, C_FG, tr(T_CLEAR_1));
    text(root, 104, 78, 200, 34, &font_xl, C_FG, tr(T_CLEAR_2));
    checks_note(more, sizeof(more), board, false);
    tr_count(line, sizeof(line), T_N_CHECKS_UP, board->checks[CHECK_UP]);
    if (text_width(&font_sm, line) + text_width(&font_sm, more) > 200) {
        tr_count(line, sizeof(line), T_N_UP, board->checks[CHECK_UP]);
    }
    size_t length = strlen(line);
    snprintf(line + length, sizeof(line) - length, "%s", more);
    text(root, 104, 120, 200, 18, &font_sm, C_MUTED, line);
}

void page_overview(lv_obj_t *root)
{
    const board_t *board = &plat_store()->board;
    bool stale = ui_stale();
    static summary_t incidents;
    static summary_t checks;
    static summary_t silent;
    incidents_summary(&incidents, board, stale);
    failing_summary(&checks, board, stale);
    bar(root, NULL);
    if (incidents.count > 0) {
        worst(root, &incidents, stale);
        second_line(root, &checks, stale);
    } else if (checks.count > 0) {
        worst(root, &checks, stale);
        second_line(root, &incidents, stale);
    } else if (board->checks[CHECK_NO_DATA] > 0 && !stale) {
        silent_summary(&silent, board);
        worst(root, &silent, false);
        second_line(root, &checks, false);
    } else {
        hero(root, board, stale);
    }
}

// Details

void page_incident(lv_obj_t *root)
{
    // Kept when the incident is resolved: the page then says so instead of closing.
    static incident_t incident;
    static int64_t resolved;
    const board_t *board = &plat_store()->board;
    const incident_t *now = NULL;
    for (int i = 0; i < board->incidents_count && now == NULL; i++) {
        if (strcmp(board->incidents[i].uid, ui_uid()) == 0) {
            now = &board->incidents[i];
        }
    }
    if (now != NULL) {
        incident = *now;
        resolved = 0;
    } else if (strcmp(incident.uid, ui_uid()) != 0 || board->incidents_total > board->incidents_count) {
        ui_home(PAGE_OVERVIEW); // or only out of the list
        return;
    } else if (resolved == 0) {
        resolved = plat_time();
    }

    char value[128];
    char since[24];
    const look_t *look = incident_look(&incident);
    int length = snprintf(value, sizeof(value), tr(T_INCIDENT_N), incident.number);
    snprintf(value + length, sizeof(value) - length, "%s%s", incident.region[0] != '\0' ? " · " : "", incident.region);
    bar(root, value);
    const char *word = tr(resolved != 0 ? T_RESOLVED : look->word);
    uint32_t color = resolved != 0 ? C_OK : look->color;
    if (resolved != 0) {
        snprintf(value, sizeof(value), tr(T_AFTER), text_duration(since, sizeof(since), resolved - incident.started));
    } else {
        snprintf(value, sizeof(value), tr(T_FOR), ui_since(since, sizeof(since), incident.started));
    }
    icon(root, 12, 32, color, resolved != 0 ? ICON_CIRCLE_CHECK : look->icon);
    text(root, 40, 30, 0, 24, &font_lg, color, word);
    text(root, 40 + text_width(&font_lg, word) + 8, 31, 0, 24, &font_md, C_MUTED, value);
    if (incident.acknowledged != 0) {
        icon(root, 288, 32, C_MUTED, ICON_CHECK_CHECK);
    }
    lv_obj_t *name = paragraph(root, 12, 58, 296, 2, &font_lg, C_FG, incident.name);
    int y = 62 + lv_obj_get_style_height(name, 0);
    paragraph(root, 12, y, 296, (HEIGHT - y) / lv_font_get_line_height(&font_sm), &font_sm, C_MUTED, incident.reason);
}

void page_checks(lv_obj_t *root)
{
    const board_t *board = &plat_store()->board;
    char list = ui_uid()[0];
    int first = atoi(ui_uid() + 1);
    const check_t *checks = list == 'f' ? board->failing : list == 's' ? board->silent : board->others;
    int count = list == 'f' ? board->failing_count : list == 's' ? board->silent_count : board->others_count;
    int total = list == 'f'   ? checks_failing(board)
                : list == 's' ? board->checks[CHECK_NO_DATA]
                              : board->checks[CHECK_VALIDATING] + board->checks[CHECK_WARNING];
    if (first >= count) { // they are fewer now
        ui_home(PAGE_OVERVIEW);
        return;
    }
    char value[128];
    if (list == 'o') {
        snprintf(value, sizeof(value), tr(T_WORTH_A_LOOK), total);
    } else {
        snprintf(value, sizeof(value), "%s · %d", tr(list == 'f' ? T_FAILING_CHECKS : T_NOT_REPORTING), total);
    }
    bar(root, value);
    int last = LV_MIN(first + ROWS, count);
    for (int i = first; i < last; i++) {
        const look_t *look = check_look(checks[i].status);
        int y = BAR + 2 + (i - first) * ROW;
        icon(root, 12, y + 8, look->color, look->icon);
        text(root, 44, y, 264, 20, &font_md, C_FG, checks[i].name);
        check_line(value, sizeof(value), &checks[i]);
        text(root, 44, y + 19, 264, 18, &font_sm, C_MUTED, value);
    }
    if (last == count && total > count) {
        snprintf(value, sizeof(value), tr(T_N_MORE), total - count);
        align_center(text(root, 8, BAR + 2 + ROWS * ROW, 304, 18, &font_sm, C_MUTED, value));
    }
}

static void small_logo(lv_obj_t *root, int x, int y)
{
    lv_obj_t *image = lv_image_create(root);
    lv_image_set_src(image, &logo);
    lv_image_set_pivot(image, 0, 0);
    lv_image_set_scale(image, LV_SCALE_NONE / 2);
    lv_obj_set_pos(image, x, y);
}

void page_about(lv_obj_t *root)
{
    const store_t *store = plat_store();
    char value[80];
    bar(root, tr(T_ABOUT));
    small_logo(root, 12, 38);
    text(root, 72, 34, 236, 24, &font_lg, C_FG, tr(T_SOLIDPING_DISPLAY));
    snprintf(value, sizeof(value), tr(T_VERSION_N), plat_version());
    text(root, 72, 59, 236, 18, &font_sm, C_MUTED, value);
    text(root, 72, 77, 236, 18, &font_sm, C_MUTED, plat_name());
    if (store->online) {
        snprintf(value, sizeof(value), "%s · %s", store->ssid, store->address);
    } else {
        snprintf(value, sizeof(value), "%s", tr(T_NOT_CONNECTED));
    }
    text(root, 72, 95, 236, 18, &font_sm, C_MUTED, value);
    paragraph(root, 12, 126, 296, 2, &font_sm, C_FG, tr(T_HOLD_TO_SET_UP));
}

// Alone on the screen

void page_boot(lv_obj_t *root)
{
    const store_t *store = plat_store();
    lv_obj_t *image = lv_image_create(root);
    lv_image_set_src(image, &logo);
    lv_obj_set_pos(image, 20, 28);
    text(root, 132, 40, 180, 34, &font_xl, C_FG, "SolidPing");
    char value[64];
    if (store->online || store->ssid[0] == '\0') {
        snprintf(value, sizeof(value), "%s", tr(T_LOADING));
    } else {
        int length = snprintf(value, sizeof(value), tr(T_CONNECTING_TO), store->ssid);
        snprintf(value + length, sizeof(value) - length, "…");
    }
    paragraph(root, 132, 80, 180, 2, &font_sm, C_MUTED, value);
    if (ui_page_age_ms() >= 30000 && store->ssid[0] != '\0') {
        paragraph(root, 12, 132, 296, 2, &font_sm, C_FG, tr(T_HOLD_TO_SET_UP));
    }
}

void page_installing(lv_obj_t *root)
{
    const update_t *update = &plat_store()->update;
    uint32_t color = ui_update_color();
    char value[100];
    set_fill(box(root, 0, 0, WIDTH, 8), color);
    set_fill(box(root, 0, HEIGHT - 8, WIDTH, 8), color);
    snprintf(value, sizeof(value), tr(T_UPDATING_TO), update->version);
    align_center(text(root, 16, 24, 288, 24, &font_lg, C_FG, value));
    panel(root, 32, 62, 256, 12, C_INPUT);
    panel(root, 32, 62, LV_MAX(12, 256 * update->percent / 100), 12, color);
    snprintf(value, sizeof(value), "%d%%", update->percent);
    align_center(text(root, 16, 82, 288, 20, &font_md, C_FG, value));
    align_center(paragraph(root, 16, 112, 288, 2, &font_sm, C_MUTED, tr(T_KEEP_PLUGGED)));
}

void page_access_lost(lv_obj_t *root)
{
    notice(root, ICON_KEY_ROUND, tr(T_NOT_SIGNED_IN), tr(T_NOT_SIGNED_IN_TEXT), tr(T_PRESS_TO_TRY));
}

void page_hotspot(lv_obj_t *root)
{
    const store_t *store = plat_store();
    if (store->join == STEP_RUNNING || store->server_check == STEP_RUNNING || store->server_check == STEP_DONE) {
        notice(root, NULL, tr(store->join == STEP_RUNNING ? T_LOADING : T_LOOKING_FOR_SOLIDPING), "", NULL);
        return;
    }
    if (store->hotspot_name[0] == '\0') {
        notice(root, NULL, tr(T_LOOKING_FOR_NETWORKS), "", NULL);
        return;
    }
    char value[80];
    snprintf(value, sizeof(value), "WIFI:T:nopass;S:%s;;", store->hotspot_name);
    qr_code(root, value);
    lv_obj_t *join = paragraph(root, 172, 16, 140, 2, &font_sm, C_MUTED, tr(T_JOIN_WITH_PHONE));
    int y = 20 + lv_obj_get_style_height(join, 0);
    text(root, 172, y, 140, 20, &font_md, C_FG, store->hotspot_name);
    lv_obj_t *open = paragraph(root, 172, y + 34, 140, 2, &font_sm, C_MUTED, tr(T_IF_NO_PAGE));
    text(root, 172, y + 38 + lv_obj_get_style_height(open, 0), 140, 20, &font_md, C_FG, "192.168.71.1");
}

void page_approve(lv_obj_t *root)
{
    const store_t *store = plat_store();
    char value[300];
    if (store->approval == STEP_DONE) {
        ui_home(PAGE_BOOT);
    } else if (store->approval == STEP_REFUSED) {
        notice(root, ICON_CIRCLE_X, tr(T_ACCESS_REFUSED), tr(T_ACCESS_REFUSED_TEXT), tr(T_PRESS_TO_TRY));
    } else if (store->approval == STEP_NO_ANSWER) {
        snprintf(value, sizeof(value), tr(T_CANNOT_REACH_TEXT), store->server);
        notice(root, ICON_CLOUD_OFF, tr(T_CANNOT_REACH), value, tr(T_PRESS_TO_TRY));
    } else if (store->approval_code[0] == '\0') {
        notice(root, NULL, tr(T_APPROVE_ACCESS), "", NULL);
    } else {
        qr_code(root, store->approval_link);
        text(root, 170, 8, 146, 18, &font_sm, C_MUTED, tr(T_SCAN));
        lv_obj_t *url = paragraph(root, 170, 26, 146, 2, &font_sm, C_FG, store->approval_url);
        int y = 28 + lv_obj_get_style_height(url, 0);
        text(root, 170, y, 146, 24, &font_lg, C_FG, store->approval_code);
        paragraph(root, 170, y + 28, 146, 4, &font_sm, C_WARN, tr(T_PICK_NO_EXPIRATION));
    }
}
