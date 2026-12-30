// The overview, the two lists and the two pages of details.
#include <stdio.h>
#include <string.h>

#include "pages.h"

static int checks_total(const board_t *board)
{
    int total = 0;
    for (int i = 0; i < CHECK_STATUSES; i++) {
        total += board->checks[i];
    }
    return total;
}

static int failing(const board_t *board)
{
    return board->checks[CHECK_DOWN] + board->checks[CHECK_DEGRADED];
}

static bool is_red(const look_t *look)
{
    return look->color == C_DOWN;
}

static const look_t *worst_incident(const board_t *board)
{
    const look_t *worst = NULL;
    for (int i = 0; i < board->incidents_count; i++) {
        const look_t *look = incident_look(&board->incidents[i]);
        if (worst == NULL || (is_red(look) && !is_red(worst))) {
            worst = look;
        }
    }
    return worst != NULL ? worst : check_look(CHECK_DOWN);
}

// "Down · 12 min · Paris"
static void incident_line(char *out, size_t size, const incident_t *incident)
{
    char since[24];
    bool declared = incident->kind >= KIND_CRITICAL;
    const char *where = declared ? tr(T_DECLARED) : incident->region;
    snprintf(out, size, "%s · %s%s%s", tr(incident_look(incident)->word), ui_since(since, sizeof(since), incident->started),
             where[0] != '\0' ? " · " : "", where);
}

static void check_line(char *out, size_t size, const check_t *check)
{
    char since[24];
    if (check->status == CHECK_NO_DATA && check->since != 0) {
        snprintf(out, size, tr(T_NO_DATA_FOR), ui_since(since, sizeof(since), check->since),
                 check->place[0] != '\0' ? check->place : check->type);
        if (text_width(&font_sm, out) <= 248) { // the width of a row
            return;
        }
    }
    snprintf(out, size, "%s%s%s · %s", tr(check_look(check->status)->word), check->since != 0 ? " · " : "",
             check->since != 0 ? ui_since(since, sizeof(since), check->since) : "", check->type);
}

// The first of the statuses that are neither up nor failing: "· 3 warnings". Empty without any.
static void note(char *out, size_t size, const board_t *board, bool with_no_data)
{
    char value[32];
    out[0] = '\0';
    if (with_no_data && board->checks[CHECK_NO_DATA] > 0) {
        tr_count(value, sizeof(value), T_N_NO_DATA, board->checks[CHECK_NO_DATA]);
    } else if (board->checks[CHECK_VALIDATING] > 0) {
        tr_count(value, sizeof(value), T_N_VALIDATING, board->checks[CHECK_VALIDATING]);
    } else if (board->checks[CHECK_WARNING] > 0) {
        tr_count(value, sizeof(value), T_N_WARNINGS, board->checks[CHECK_WARNING]);
    } else {
        return;
    }
    snprintf(out, size, " · %s", value);
}

// Overview

static void on_check(lv_event_t *event)
{
    ui_open(PAGE_CHECK, scroll_row_uid(lv_event_get_current_target(event)));
}

static lv_obj_t *s_heard; // the label that counts, NULL when it is not on screen

static void on_heard_deleted(lv_event_t *event)
{
    s_heard = NULL;
}

// Changes this label only: drawing the whole page every second could be seen.
void overview_tick(void)
{
    if (s_heard == NULL) {
        return;
    }
    char value[16];
    snprintf(value, sizeof(value), "%d s", LV_MAX(0, (int)((plat_uptime_ms() - plat_store()->heard_ms) / 1000)));
    if (strcmp(value, lv_label_get_text(s_heard)) != 0) {
        lv_label_set_text(s_heard, value);
    }
}

static void top_bar(lv_obj_t *root, const store_t *store, bool stale)
{
    char value[128];
    char age[24];
    uint32_t alarm = ui_lost() ? C_LOST : C_WARN;
    if (stale) {
        set_fill(box(root, 0, 0, 320, HEADER), ui_lost() ? C_LOST_TINT : C_WARN_TINT);
        icon(root, 12, 10, alarm, store->online ? ICON_CLOUD_OFF : ICON_WIFI_OFF);
        snprintf(value, sizeof(value), tr(T_CAUSE_OLD), tr(store->online ? T_NO_SERVER : T_NO_WIFI), ui_age(age, sizeof(age)));
        text(root, 40, 11, 196, 18, &font_sm, alarm, value);
    } else {
        static const text_id_t words[] = {T_RECONNECTING, T_LIVE, T_EVERY_30_S};
        static const uint32_t dots[] = {C_WARN, C_OK, C_MUTED};
        lv_obj_t *dot = panel(root, 12, 16, 8, 8, dots[store->link]);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        snprintf(value, sizeof(value), "%s · %s", tr(words[store->link]), store->org_name);
        int width = 210;
        if (ui_prefs.show_heard) {
            int x = ui_prefs.sound ? 228 : 200;
            s_heard = align_right(text(root, x, 11, 36, 18, &font_sm, C_MUTED, ""));
            lv_obj_add_event_cb(s_heard, on_heard_deleted, LV_EVENT_DELETE, NULL);
            overview_tick();
            width = x - 8 - 26;
        }
        text(root, 26, 11, width, 18, &font_sm, store->link == LINK_DOWN ? C_WARN : C_MUTED, value);
        if (!ui_prefs.sound) {
            icon(root, 244, 10, C_MUTED, ICON_VOLUME_X);
        }
    }
    icon(root, 286, 10, stale ? alarm : C_MUTED, ICON_SETTINGS);
    hit_area(root, 272, 0, 48, 42, on_open, (void *)PAGE_SETTINGS);
}

static void hero(lv_obj_t *root, const board_t *board, bool stale)
{
    char line[80];
    char more[40];
    int up = board->checks[CHECK_UP];
    bool clear = false;
    const char *symbol = ICON_CIRCLE_CHECK;
    const char *first = tr(T_CLEAR_1);
    const char *second = tr(T_CLEAR_2);
    note(more, sizeof(more), board, false);
    tr_count(line, sizeof(line), T_N_CHECKS_UP, up);
    if (text_width(&font_sm, line) + text_width(&font_sm, more) > 196) {
        tr_count(line, sizeof(line), T_N_UP, up);
    }
    size_t length = strlen(line);
    snprintf(line + length, sizeof(line) - length, "%s", more);
    if (checks_total(board) == 0) {
        symbol = ICON_CIRCLE_DASHED;
        first = tr(T_NO_CHECKS);
        second = "";
    } else {
        clear = board->checks[CHECK_NO_DATA] == 0; // else only drawn when not live
    }

    if (stale) {
        bool lost = ui_lost();
        panel(root, 8, 44, 304, 120, lost ? C_LOST_TINT : C_PANEL);
        icon_big(root, 28, 72, lost ? C_LOST : C_MUTED, plat_store()->online ? ICON_CLOUD_OFF : ICON_WIFI_OFF);
        text(root, 108, 56, 196, 34, &font_xl, lost ? C_LOST : C_FG, tr(T_NOT_LIVE));
        char age[24];
        char value[128];
        snprintf(value, sizeof(value), tr(T_LAST_UPDATE), ui_age(age, sizeof(age)));
        if (clear) {
            size_t used = strlen(value);
            snprintf(value + used, sizeof(value) - used, " %s", tr(T_WAS_CLEAR));
        }
        paragraph(root, 108, 96, 196, 3, &font_sm, C_MUTED, value);
        return;
    }
    panel(root, 8, 44, 304, 120, clear ? C_OK_TINT : C_PANEL);
    icon_big(root, 28, 72, clear ? C_OK : C_MUTED, symbol);
    text(root, 108, 56, 196, 34, &font_xl, C_FG, first);
    if (second[0] == '\0') {
        text(root, 108, 96, 196, 18, &font_sm, C_MUTED, tr(T_ADD_A_CHECK));
        return;
    }
    text(root, 108, 90, 196, 34, &font_xl, C_FG, second);
    text(root, 108, 128, 196, 18, &font_sm, C_MUTED, line);
}

static lv_obj_t *link_panel(lv_obj_t *root, int x, int y, int w, int h, uint32_t color, page_t page)
{
    lv_obj_t *obj = panel(root, x, y, w, h, color);
    if (color == C_PANEL) {
        lv_obj_set_style_bg_color(obj, lv_color_hex(C_INPUT), LV_STATE_PRESSED);
    } else {
        lv_obj_set_style_bg_opa(obj, LV_OPA_80, LV_STATE_PRESSED);
    }
    on_click(obj, on_open, (void *)(intptr_t)page);
    return obj;
}

static void tile(lv_obj_t *root, int x, const char *label, page_t page, bool stale)
{
    lv_obj_t *obj = link_panel(root, x, 172, 148, 64, C_PANEL, page);
    text(obj, 12, 6, 100, 34, &font_xl, stale ? C_MUTED : C_FG, stale ? "–" : "0");
    icon(obj, 120, 12, C_MUTED, ICON_CHEVRON_RIGHT);
    text(obj, 12, 40, 132, 18, &font_sm, C_MUTED, label);
}

// What a panel says, whatever its size.
typedef struct {
    page_t page;
    int count;
    char label[40];
    char short_label[32]; // when the other one does not fit
    char second[64];
    char more[40]; // after second, when there is room
    const look_t *look;
    bool solid;
    // The first row of its list, shown by a big panel.
    const look_t *row;
    const char *name;
    char line[128];
} summary_t;

static void number_and_label(lv_obj_t *obj, const summary_t *summary, int y, int icon_y, uint32_t number, uint32_t color,
                             uint32_t quiet)
{
    char count[8];
    text_count(count, sizeof(count), summary->count);
    text(obj, 12, y, 0, 56, &font_num, number, count);
    int x = 12 + text_width(&font_num, count) + 12;
    bool alone = summary->second[0] == '\0';
    bool fits = summary->count < 100 && x + text_width(&font_lg, summary->label) <= 272;
    text(obj, x, alone ? y + 16 : y + 4, 0, 24, &font_lg, color, fits ? summary->label : summary->short_label);
    char second[128];
    snprintf(second, sizeof(second), "%s%s", summary->second, summary->more);
    bool room = x + text_width(&font_sm, second) <= 272;
    text(obj, x, y + 30, LV_MAX(272 - x, 40), 18, &font_sm, quiet, room ? second : summary->second);
    icon(obj, 276, icon_y, quiet, ICON_CHEVRON_RIGHT);
}

static lv_obj_t *big_panel(lv_obj_t *root, int y, const summary_t *summary, bool stale)
{
    const look_t *look = summary->look;
    bool solid = summary->solid && !stale;
    lv_obj_t *obj = link_panel(root, 8, y, 304, 120, stale ? C_PANEL : solid ? look->fill : look->tint, summary->page);
    uint32_t number = stale ? C_MUTED : solid ? look->on_fill : look->color;
    uint32_t color = solid ? look->on_fill : C_FG;
    uint32_t quiet = solid ? look->on_fill : C_MUTED;
    int border = !solid && !stale ? 1 : 0; // inside the panel: its children move by as much
    if (border) {
        lv_obj_set_style_border_width(obj, 1, 0);
        lv_obj_set_style_border_color(obj, lv_color_hex(look->color), 0);
        lv_obj_set_style_pad_all(obj, -1, 0);
    }
    number_and_label(obj, summary, 6, 24, number, color, quiet);
    icon(obj, 12, 68, stale ? C_MUTED : solid ? look->on_fill : summary->row->color, summary->row->icon);
    text(obj, 40, 66, 252, 24, &font_lg, color, summary->name);
    text(obj, 40, 92, 252, 18, &font_sm, quiet, summary->line);
    return obj;
}

static void small_panel(lv_obj_t *root, int y, const summary_t *summary, bool stale)
{
    lv_obj_t *obj = link_panel(root, 8, y, 304, 64, C_PANEL, summary->page);
    uint32_t number = stale || summary->count == 0 ? C_MUTED : summary->look->color;
    number_and_label(obj, summary, 4, 22, number, C_FG, C_MUTED);
}

static void incidents_summary(summary_t *out, const board_t *board, bool stale)
{
    int total = board->incidents_total;
    int waiting = 0;
    for (int i = 0; i < board->incidents_count; i++) {
        waiting += board->incidents[i].acknowledged == 0;
    }
    bool cut = total > board->incidents_count;
    *out = (summary_t){
        .page = PAGE_INCIDENTS,
        .count = total,
        .look = worst_incident(board),
        .solid = waiting > 0 || cut,
    };
    tr_count(out->label, sizeof(out->label), T_LABEL_INCIDENTS, total);
    tr_count(out->short_label, sizeof(out->short_label), T_LABEL_INCIDENTS_SHORT, total);
    if (total == 0) {
        return;
    }
    if (stale) {
        snprintf(out->second, sizeof(out->second), "%s", tr(T_LAST_KNOWN));
    } else if (cut) {
        tr_count(out->second, sizeof(out->second), T_N_LISTED, board->incidents_count);
    } else if (waiting > 0) {
        tr_count(out->second, sizeof(out->second), T_N_NOT_ACKNOWLEDGED, waiting);
    } else {
        tr_count(out->second, sizeof(out->second), T_ALL_ACKNOWLEDGED, total);
    }
    if (board->incidents_count > 0) {
        const incident_t *first = &board->incidents[0];
        out->row = incident_look(first);
        out->name = first->name;
        incident_line(out->line, sizeof(out->line), first);
    } else {
        out->row = out->look;
        out->name = "";
    }
}

static void failing_summary(summary_t *out, const board_t *board, bool stale)
{
    int total = failing(board);
    *out = (summary_t){
        .page = PAGE_CHECKS,
        .count = total,
        .look = check_look(board->checks[CHECK_DOWN] > 0 ? CHECK_DOWN : CHECK_DEGRADED),
    };
    tr_count(out->label, sizeof(out->label), T_LABEL_FAILING, total);
    tr_count(out->short_label, sizeof(out->short_label), T_LABEL_FAILING_SHORT, total);
    if (stale) {
        snprintf(out->second, sizeof(out->second), "%s", tr(T_LAST_KNOWN));
    } else {
        tr_count(out->second, sizeof(out->second), T_OF, checks_total(board));
        note(out->more, sizeof(out->more), board, true);
    }
    if (board->failing_count > 0) {
        const check_t *first = &board->failing[0];
        out->row = check_look(first->status);
        out->name = first->name;
        check_line(out->line, sizeof(out->line), first);
    } else {
        out->row = out->look;
        out->name = "";
    }
}

// Checks without a recent result: nothing measures them any more, which says nothing about what they check.
static void silent_summary(summary_t *out, const board_t *board)
{
    int total = board->checks[CHECK_NO_DATA];
    *out = (summary_t){
        .page = PAGE_SILENT,
        .count = total,
        .look = check_look(CHECK_NO_DATA),
        .row = check_look(CHECK_NO_DATA),
        .name = "",
    };
    tr_count(out->label, sizeof(out->label), T_LABEL_SILENT, total);
    tr_count(out->short_label, sizeof(out->short_label), T_LABEL_SILENT_SHORT, total);
    tr_count(out->second, sizeof(out->second), T_N_CHECKS_UP, board->checks[CHECK_UP]);
    if (board->silent_count > 0) {
        out->name = board->silent[0].name;
        check_line(out->line, sizeof(out->line), &board->silent[0]);
    }
}

void page_overview(lv_obj_t *root)
{
    const store_t *store = plat_store();
    const board_t *board = &store->board;
    bool stale = ui_stale();
    static summary_t incidents;
    static summary_t checks;
    incidents_summary(&incidents, board, stale);
    failing_summary(&checks, board, stale);

    top_bar(root, store, stale);
    if (incidents.count > 0) {
        big_panel(root, 44, &incidents, stale);
        small_panel(root, 172, &checks, stale);
    } else if (checks.count > 0) {
        small_panel(root, 44, &incidents, stale);
        big_panel(root, 116, &checks, stale);
    } else {
        if (board->checks[CHECK_NO_DATA] > 0 && !stale) {
            static summary_t silent;
            silent_summary(&silent, board);
            lv_obj_t *obj = big_panel(root, 44, &silent, false);
            if (silent.count == 1 && board->silent_count == 1) { // no need for a list
                lv_obj_remove_event_cb(obj, on_open);
                scroll_row(obj, board->silent[0].uid);
                on_click(obj, on_check, NULL);
            }
        } else {
            hero(root, board, stale);
        }
        tile(root, 8, tr(T_OPEN_INCIDENTS), PAGE_INCIDENTS, stale);
        tile(root, 164, tr(T_FAILING_CHECKS), PAGE_CHECKS, stale);
    }
}

// Lists

static void on_incident(lv_event_t *event)
{
    ui_open(PAGE_INCIDENT, scroll_row_uid(lv_event_get_current_target(event)));
}

static void row(lv_obj_t *area, int *y, const char *uid, const look_t *look, const char *name, const char *line,
                bool acknowledged, lv_event_cb_t callback)
{
    lv_obj_t *obj = panel(area, 8, *y, 304, 56, C_PANEL);
    lv_obj_set_style_bg_color(obj, lv_color_hex(C_INPUT), LV_STATE_PRESSED);
    on_click(obj, callback, NULL);
    icon(obj, 12, 18, look->color, look->icon);
    int width = acknowledged ? 220 : 248;
    text(obj, 44, 8, width, 20, &font_md, C_FG, name);
    text(obj, 44, 30, width, 18, &font_sm, C_MUTED, line);
    if (acknowledged) {
        icon(obj, 272, 18, C_MUTED, ICON_CHECK_CHECK);
    }
    scroll_row(obj, uid);
    *y += 60;
}

static void more_row(lv_obj_t *area, int *y, int hidden)
{
    if (hidden <= 0) {
        return;
    }
    char value[48];
    snprintf(value, sizeof(value), tr(T_N_MORE), hidden);
    align_center(text(area, 8, *y, 304, 44, &font_sm, C_MUTED, value));
    *y += 48;
}

static void list_header(lv_obj_t *root, const char *title, int count)
{
    header(root, title);
    char value[8];
    align_right(text(root, 264, 8, 48, 24, &font_lg, C_MUTED, text_count(value, sizeof(value), count)));
}

static void nothing(lv_obj_t *area, const char *value)
{
    bool stale = ui_stale();
    icon_big(area, 128, 40, stale ? C_MUTED : C_OK, stale ? ICON_CLOCK : ICON_CIRCLE_CHECK);
    align_center(text(area, 16, 116, 288, 20, &font_md, C_FG, value));
}

void page_incidents(lv_obj_t *root)
{
    const board_t *board = &plat_store()->board;
    list_header(root, tr(T_OPEN_INCIDENTS), board->incidents_total);
    lv_obj_t *area = scroll_area(root);
    int y = 0;
    for (int i = 0; i < board->incidents_count; i++) {
        const incident_t *incident = &board->incidents[i];
        char line[128];
        incident_line(line, sizeof(line), incident);
        row(area, &y, incident->uid, incident_look(incident), incident->name, line, incident->acknowledged != 0,
            on_incident);
    }
    more_row(area, &y, board->incidents_total - board->incidents_count);
    if (board->incidents_total == 0) {
        nothing(area, tr(T_NO_OPEN_INCIDENTS));
    }
    box(area, 0, y, 1, 4);
    stale_strip(root);
}

static void check_rows(lv_obj_t *area, int *y, const check_t *checks, int count)
{
    for (int i = 0; i < count; i++) {
        char line[128];
        check_line(line, sizeof(line), &checks[i]);
        row(area, y, checks[i].uid, check_look(checks[i].status), checks[i].name, line, false, on_check);
    }
}

void page_checks(lv_obj_t *root)
{
    const board_t *board = &plat_store()->board;
    int total = failing(board);
    int silent = board->checks[CHECK_NO_DATA];
    int others = board->checks[CHECK_VALIDATING] + board->checks[CHECK_WARNING] + silent;
    list_header(root, tr(T_FAILING_CHECKS), total);
    lv_obj_t *area = scroll_area(root);
    int y = 0;
    check_rows(area, &y, board->failing, board->failing_count);
    more_row(area, &y, total - board->failing_count);
    if (total == 0 && others == 0) {
        nothing(area, tr(T_NO_FAILING_CHECKS));
    } else if (total == 0) {
        bool stale = ui_stale();
        icon(area, 20, y + 12, stale ? C_MUTED : C_OK, stale ? ICON_CLOCK : ICON_CIRCLE_CHECK);
        text(area, 52, y, 248, 44, &font_md, C_FG, tr(T_NO_FAILING_CHECKS));
        y += 44;
    }
    if (others > 0) {
        char value[48];
        snprintf(value, sizeof(value), tr(T_WORTH_A_LOOK), others);
        text(area, 16, y, 288, 32, &font_sm, C_MUTED, value);
        y += 32;
        check_rows(area, &y, board->silent, board->silent_count);
        more_row(area, &y, silent - board->silent_count);
        check_rows(area, &y, board->others, board->others_count);
        more_row(area, &y, others - silent - board->others_count);
    }
    box(area, 0, y, 1, 4);
    stale_strip(root);
}

void page_silent(lv_obj_t *root)
{
    const board_t *board = &plat_store()->board;
    int total = board->checks[CHECK_NO_DATA];
    list_header(root, tr(T_NOT_REPORTING), total);
    lv_obj_t *area = scroll_area(root);
    int y = 0;
    check_rows(area, &y, board->silent, board->silent_count);
    more_row(area, &y, total - board->silent_count);
    if (total == 0) {
        nothing(area, tr(T_ALL_REPORT));
    }
    box(area, 0, y, 1, 4);
    stale_strip(root);
}

// Details

static void status_block(lv_obj_t *area, int *y, uint32_t color, const char *symbol, const char *word, const char *since)
{
    icon(area, 16, *y + 2, color, symbol);
    text(area, 44, *y, 0, 24, &font_lg, color, word);
    text(area, 44 + text_width(&font_lg, word) + 8, *y + 1, 0, 24, &font_md, C_MUTED, since);
    *y += 32;
}

static void text_block(lv_obj_t *area, int *y, int lines, const lv_font_t *font, uint32_t color, const char *value)
{
    if (value[0] == '\0') {
        return;
    }
    lv_obj_t *obj = paragraph(area, 16, *y, 288, lines, font, color, value);
    *y += lv_obj_get_style_height(obj, 0) + 8;
}

static void separator(lv_obj_t *area, int *y)
{
    set_fill(box(area, 16, *y, 288, 1), C_LINE);
    *y += 6;
}

static void field(lv_obj_t *area, int *y, const char *label, const char *value, int lines)
{
    if (value[0] == '\0') {
        return;
    }
    text(area, 16, *y, 112, 28, &font_sm, C_MUTED, label);
    lv_obj_t *obj = paragraph(area, 132, *y + 4, 172, lines, &font_md, C_FG, value);
    *y += lv_obj_get_style_height(obj, 0) + 8;
}

static void ago_field(lv_obj_t *area, int *y, const char *label, int64_t time)
{
    if (time == 0) {
        return;
    }
    char since[24];
    char value[32];
    snprintf(value, sizeof(value), tr(T_AGO), ui_since(since, sizeof(since), time));
    field(area, y, label, value, 1);
}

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
    } else if (strcmp(incident.uid, ui_uid()) != 0) {
        ui_back(); // resolved between the tap and now
        return;
    } else if (resolved == 0 && board->incidents_total <= board->incidents_count) {
        resolved = plat_time();
    }

    char value[64];
    char since[24];
    snprintf(value, sizeof(value), tr(T_INCIDENT_N), incident.number);
    header(root, value);
    lv_obj_t *area = scroll_area(root);
    int y = 8;
    if (resolved != 0) {
        snprintf(value, sizeof(value), tr(T_AFTER), text_duration(since, sizeof(since), resolved - incident.started));
        status_block(area, &y, C_OK, ICON_CIRCLE_CHECK, tr(T_RESOLVED), value);
    } else {
        const look_t *look = incident_look(&incident);
        snprintf(value, sizeof(value), tr(T_FOR), ui_since(since, sizeof(since), incident.started));
        status_block(area, &y, look->color, look->icon, tr(look->word), value);
    }
    text_block(area, &y, 4, &font_lg, C_FG, incident.name);
    text_block(area, &y, 10, &font_md, C_FG, incident.reason);
    separator(area, &y);
    ago_field(area, &y, tr(T_STARTED), incident.started);
    if (incident.acknowledged != 0) {
        ago_field(area, &y, tr(T_ACKNOWLEDGED), incident.acknowledged);
    } else if (resolved == 0) {
        field(area, &y, tr(T_ACKNOWLEDGED), tr(T_NOT_YET), 1);
    }
    ago_field(area, &y, tr(T_ESCALATED), incident.escalated);
    snprintf(value, sizeof(value), "%d", incident.failures);
    field(area, &y, tr(T_FAILURES), incident.failures > 0 ? value : "", 1);
    field(area, &y, tr(T_REGION), incident.region, 1);
    field(area, &y, tr(T_SOURCE), incident.kind >= KIND_CRITICAL ? tr(T_BY_A_PERSON) : "", 1);
    box(area, 0, y, 1, 16);
    stale_strip(root);
}

static const check_t *listed_check(const board_t *board, const char *uid)
{
    for (int i = 0; i < board->failing_count; i++) {
        if (strcmp(board->failing[i].uid, uid) == 0) {
            return &board->failing[i];
        }
    }
    for (int i = 0; i < board->others_count; i++) {
        if (strcmp(board->others[i].uid, uid) == 0) {
            return &board->others[i];
        }
    }
    for (int i = 0; i < board->silent_count; i++) {
        if (strcmp(board->silent[i].uid, uid) == 0) {
            return &board->silent[i];
        }
    }
    return NULL;
}

static void format_period(char *out, size_t size, int seconds)
{
    if (seconds <= 0) {
        out[0] = '\0';
    } else if (seconds < 60) {
        snprintf(out, size, "%d s", seconds);
    } else {
        text_duration(out, size, seconds);
    }
}

// In place of the message of the last result, which describes a past that nothing confirms.
static void silence(char *out, size_t size, const check_details_t *details)
{
    char period[24];
    format_period(period, sizeof(period), details->period_s);
    if (period[0] != '\0') {
        snprintf(out, size, tr(T_SILENT_EVERY), period);
    } else {
        snprintf(out, size, "%s", tr(T_SILENT));
    }
    size_t used = strlen(out);
    char agent[128] = "";
    if (strcmp(details->agent_status, "deleted") == 0) {
        snprintf(agent, sizeof(agent), "%s", tr(T_AGENT_DELETED));
    } else if (strcmp(details->agent_status, "revoked") == 0) {
        snprintf(agent, sizeof(agent), tr(T_AGENT_REVOKED), details->agent);
    } else if (strcmp(details->agent_status, "offline") == 0) {
        snprintf(agent, sizeof(agent), tr(T_AGENT_OFFLINE), details->agent);
    }
    if (agent[0] != '\0') {
        snprintf(out + used, size - used, " %s", agent);
    }
}

// The server says it in English. A word that is not known here stays as it is.
static const char *result_word(const char *result)
{
    static const struct {
        const char *result;
        text_id_t word;
    } words[] = {{"Up", T_UP}, {"Warning", T_WARNING}, {"Down", T_DOWN}, {"Timeout", T_TIMEOUT}, {"Error", T_ERROR}};
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
        if (strcmp(result, words[i].result) == 0) {
            return tr(words[i].word);
        }
    }
    return result;
}

void page_check(lv_obj_t *root)
{
    static check_t check; // until the details are there
    const store_t *store = plat_store();
    const check_details_t *details = &store->details;
    bool ready = details->state == DETAILS_READY && strcmp(details->check.uid, ui_uid()) == 0;
    const check_t *listed = listed_check(&store->board, ui_uid());
    if (ready) {
        check = details->check;
    } else if (listed != NULL) {
        check = *listed;
    } else if (strcmp(check.uid, ui_uid()) != 0) {
        ui_back();
        return;
    }

    char value[64];
    char since[24];
    header(root, tr(T_CHECK));
    lv_obj_t *area = scroll_area(root);
    int y = 8;
    const look_t *look = check_look(check.status);
    snprintf(value, sizeof(value), tr(T_FOR), ui_since(since, sizeof(since), check.since));
    status_block(area, &y, look->color, look->icon, tr(look->word), check.since != 0 ? value : "");
    text_block(area, &y, 4, &font_lg, C_FG, check.name);
    if (ready && check.status == CHECK_NO_DATA) {
        char why[400];
        silence(why, sizeof(why), details);
        text_block(area, &y, 10, &font_md, C_FG, why);
    } else if (ready) {
        text_block(area, &y, 10, &font_md, C_FG, details->message);
    } else {
        static const text_id_t words[] = {
            [DETAILS_LOADING] = T_LOADING,
            [DETAILS_READY] = T_LOADING, // of the previous page
            [DETAILS_FAILED] = T_MESSAGE_FAILED,
            [DETAILS_GONE] = T_CHECK_GONE,
        };
        text_block(area, &y, 1, &font_md, C_MUTED, tr(words[details->state]));
    }
    separator(area, &y);
    if (ready) {
        ago_field(area, &y, tr(T_LAST_CHECKED), details->checked);
        field(area, &y, tr(T_LAST_RESULT), result_word(details->result), 1);
        if (details->duration_ms >= 1000) {
            snprintf(value, sizeof(value), tr(T_SECONDS), details->duration_ms / 1000, details->duration_ms % 1000 / 100);
        } else {
            snprintf(value, sizeof(value), "%d ms", details->duration_ms);
        }
        field(area, &y, tr(T_RESPONSE_TIME), details->duration_ms >= 0 ? value : "", 1);
        field(area, &y, tr(T_TARGET), details->target, 1);
    }
    field(area, &y, tr(T_TYPE), check.type, 1);
    if (ready) {
        format_period(value, sizeof(value), details->period_s);
        field(area, &y, tr(T_EVERY), value, 1);
        field(area, &y, tr(T_REGIONS), details->regions, 4);
    }
    box(area, 0, y, 1, 16);
    stale_strip(root);
}
