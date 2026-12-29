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
    const char *where = declared ? "declared" : incident->region;
    snprintf(out, size, "%s · %s%s%s", incident_look(incident)->word, ui_since(since, sizeof(since), incident->started),
             where[0] != '\0' ? " · " : "", where);
}

static void check_line(char *out, size_t size, const check_t *check)
{
    char since[24];
    if (check->status == CHECK_NO_DATA && check->since != 0) {
        snprintf(out, size, "No data for %s · %s", ui_since(since, sizeof(since), check->since),
                 check->place[0] != '\0' ? check->place : check->type);
        return;
    }
    snprintf(out, size, "%s%s%s · %s", check_look(check->status)->word, check->since != 0 ? " · " : "",
             check->since != 0 ? ui_since(since, sizeof(since), check->since) : "", check->type);
}

// The first of the statuses that are neither up nor failing: "· 3 warnings". Empty without any.
static void note(char *out, size_t size, const board_t *board, bool with_no_data)
{
    out[0] = '\0';
    if (with_no_data && board->checks[CHECK_NO_DATA] > 0) {
        snprintf(out, size, " · %d no data", board->checks[CHECK_NO_DATA]);
    } else if (board->checks[CHECK_VALIDATING] > 0) {
        snprintf(out, size, " · %d validating", board->checks[CHECK_VALIDATING]);
    } else if (board->checks[CHECK_WARNING] > 0) {
        int count = board->checks[CHECK_WARNING];
        snprintf(out, size, " · %d warning%s", count, count == 1 ? "" : "s");
    }
}

// Overview

static void on_check(lv_event_t *event)
{
    ui_open(PAGE_CHECK, scroll_row_uid(lv_event_get_current_target(event)));
}

static void top_bar(lv_obj_t *root, const store_t *store, bool stale)
{
    char value[128];
    char age[24];
    if (stale) {
        set_fill(box(root, 0, 0, 320, HEADER), C_WARN_TINT);
        icon(root, 12, 10, C_WARN, store->online ? ICON_CLOUD_OFF : ICON_WIFI_OFF);
        snprintf(value, sizeof(value), "%s · %s old", store->online ? "No server" : "No Wi-Fi", ui_age(age, sizeof(age)));
        text(root, 40, 11, 196, 18, &font_sm, C_WARN, value);
    } else {
        static const char *const words[] = {"Reconnecting", "Live", "Every 30 s"};
        static const uint32_t dots[] = {C_WARN, C_OK, C_MUTED};
        lv_obj_t *dot = panel(root, 12, 16, 8, 8, dots[store->link]);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        snprintf(value, sizeof(value), "%s · %s", words[store->link], store->org_name);
        text(root, 26, 11, 210, 18, &font_sm, store->link == LINK_DOWN ? C_WARN : C_MUTED, value);
        if (!ui_prefs.sound) {
            icon(root, 244, 10, C_MUTED, ICON_VOLUME_X);
        }
    }
    icon(root, 286, 10, stale ? C_WARN : C_MUTED, ICON_SETTINGS);
    hit_area(root, 272, 0, 48, 42, on_open, (void *)PAGE_SETTINGS);
}

static void hero(lv_obj_t *root, const board_t *board, bool stale)
{
    char line[64];
    char more[32];
    int up = board->checks[CHECK_UP];
    bool clear = false;
    const char *symbol = ICON_CIRCLE_CHECK;
    const char *first = "All systems";
    const char *second = "operational";
    note(more, sizeof(more), board, false);
    snprintf(line, sizeof(line), "%d check%s up%s", up, up == 1 ? "" : "s", more);
    if (checks_total(board) == 0) {
        symbol = ICON_CIRCLE_DASHED;
        first = "No checks yet";
        second = "";
    } else {
        clear = board->checks[CHECK_NO_DATA] == 0; // else only drawn when not live
    }

    if (stale) {
        panel(root, 8, 44, 304, 120, C_PANEL);
        icon_big(root, 28, 72, C_MUTED, plat_store()->online ? ICON_CLOUD_OFF : ICON_WIFI_OFF);
        text(root, 108, 56, 196, 34, &font_xl, C_FG, "Not live");
        char age[24];
        char value[96];
        snprintf(value, sizeof(value), "Last update %s ago.%s", ui_age(age, sizeof(age)),
                 clear ? " All systems were operational." : "");
        paragraph(root, 108, 96, 196, 3, &font_sm, C_MUTED, value);
        return;
    }
    panel(root, 8, 44, 304, 120, clear ? C_OK_TINT : C_PANEL);
    icon_big(root, 28, 72, clear ? C_OK : C_MUTED, symbol);
    text(root, 108, 56, 196, 34, &font_xl, C_FG, first);
    if (second[0] == '\0') {
        text(root, 108, 96, 196, 18, &font_sm, C_MUTED, "Add a check in SolidPing.");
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
    text(obj, 12, 40, 124, 18, &font_sm, C_MUTED, label);
}

// What a panel says, whatever its size.
typedef struct {
    page_t page;
    int count;
    const char *label;
    char second[64];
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
    text(obj, x, alone ? y + 16 : y + 4, 0, 24, &font_lg, color, summary->label);
    text(obj, x, y + 30, LV_MAX(272 - x, 40), 18, &font_sm, quiet, summary->second);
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
        .label = total >= 100 ? "incidents" : total == 1 ? "open incident" : "open incidents",
        .look = worst_incident(board),
        .solid = waiting > 0 || cut,
    };
    if (total == 0) {
        return;
    }
    if (stale) {
        snprintf(out->second, sizeof(out->second), "last known");
    } else if (cut) {
        snprintf(out->second, sizeof(out->second), "%d listed", board->incidents_count);
    } else if (waiting > 0) {
        snprintf(out->second, sizeof(out->second), "%d not acknowledged", waiting);
    } else {
        snprintf(out->second, sizeof(out->second), total == 1 ? "Acknowledged" : "All acknowledged");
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
        .label = total >= 100 ? "failing" : total == 1 ? "failing check" : "failing checks",
        .look = check_look(board->checks[CHECK_DOWN] > 0 ? CHECK_DOWN : CHECK_DEGRADED),
    };
    char more[32] = "";
    if (total < 100) {
        note(more, sizeof(more), board, true);
    }
    if (stale) {
        snprintf(out->second, sizeof(out->second), "last known");
    } else {
        snprintf(out->second, sizeof(out->second), "of %d%s", checks_total(board), more);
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
    int up = board->checks[CHECK_UP];
    *out = (summary_t){
        .page = PAGE_SILENT,
        .count = total,
        .label = total >= 100 ? "silent" : "not reporting",
        .look = check_look(CHECK_NO_DATA),
        .row = check_look(CHECK_NO_DATA),
        .name = "",
    };
    snprintf(out->second, sizeof(out->second), "%d other check%s up", up, up == 1 ? "" : "s");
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
        tile(root, 8, "Open incidents", PAGE_INCIDENTS, stale);
        tile(root, 164, "Failing checks", PAGE_CHECKS, stale);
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
    snprintf(value, sizeof(value), "%d more in SolidPing", hidden);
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
    list_header(root, "Open incidents", board->incidents_total);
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
        nothing(area, "No open incidents");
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
    list_header(root, "Failing checks", total);
    lv_obj_t *area = scroll_area(root);
    int y = 0;
    check_rows(area, &y, board->failing, board->failing_count);
    more_row(area, &y, total - board->failing_count);
    if (total == 0 && others == 0) {
        nothing(area, "No failing checks");
    } else if (total == 0) {
        bool stale = ui_stale();
        icon(area, 20, y + 12, stale ? C_MUTED : C_OK, stale ? ICON_CLOCK : ICON_CIRCLE_CHECK);
        text(area, 52, y, 248, 44, &font_md, C_FG, "No failing checks");
        y += 44;
    }
    if (others > 0) {
        char value[48];
        snprintf(value, sizeof(value), "Also worth a look · %d", others);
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
    list_header(root, "Not reporting", total);
    lv_obj_t *area = scroll_area(root);
    int y = 0;
    check_rows(area, &y, board->silent, board->silent_count);
    more_row(area, &y, total - board->silent_count);
    if (total == 0) {
        nothing(area, "All checks report");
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
    snprintf(value, sizeof(value), "%s ago", ui_since(since, sizeof(since), time));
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
    snprintf(value, sizeof(value), "Incident #%d", incident.number);
    header(root, value);
    lv_obj_t *area = scroll_area(root);
    int y = 8;
    if (resolved != 0) {
        snprintf(value, sizeof(value), "after %s", text_duration(since, sizeof(since), resolved - incident.started));
        status_block(area, &y, C_OK, ICON_CIRCLE_CHECK, "Resolved", value);
    } else {
        const look_t *look = incident_look(&incident);
        snprintf(value, sizeof(value), "for %s", ui_since(since, sizeof(since), incident.started));
        status_block(area, &y, look->color, look->icon, look->word, value);
    }
    text_block(area, &y, 4, &font_lg, C_FG, incident.name);
    text_block(area, &y, 10, &font_md, C_FG, incident.reason);
    separator(area, &y);
    ago_field(area, &y, "Started", incident.started);
    if (incident.acknowledged != 0) {
        ago_field(area, &y, "Acknowledged", incident.acknowledged);
    } else if (resolved == 0) {
        field(area, &y, "Acknowledged", "Not yet", 1);
    }
    ago_field(area, &y, "Escalated", incident.escalated);
    snprintf(value, sizeof(value), "%d", incident.failures);
    field(area, &y, "Failures", incident.failures > 0 ? value : "", 1);
    field(area, &y, "Region", incident.region, 1);
    field(area, &y, "Source", incident.kind >= KIND_CRITICAL ? "Declared by a person" : "", 1);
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
    int used = snprintf(out, size, "No result%s%s. The service itself may be fine.",
                        period[0] != '\0' ? ", although it should run every " : " lately", period);
    if (strcmp(details->agent_status, "deleted") == 0) {
        snprintf(out + used, size - used, " Its agent was deleted.");
    } else if (strcmp(details->agent_status, "revoked") == 0) {
        snprintf(out + used, size - used, " Its agent %s was revoked.", details->agent);
    } else if (strcmp(details->agent_status, "offline") == 0) {
        snprintf(out + used, size - used, " Its agent %s is offline.", details->agent);
    }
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
    header(root, "Check");
    lv_obj_t *area = scroll_area(root);
    int y = 8;
    const look_t *look = check_look(check.status);
    snprintf(value, sizeof(value), "for %s", ui_since(since, sizeof(since), check.since));
    status_block(area, &y, look->color, look->icon, look->word, check.since != 0 ? value : "");
    text_block(area, &y, 4, &font_lg, C_FG, check.name);
    if (ready && check.status == CHECK_NO_DATA) {
        char why[256];
        silence(why, sizeof(why), details);
        text_block(area, &y, 10, &font_md, C_FG, why);
    } else if (ready) {
        text_block(area, &y, 10, &font_md, C_FG, details->message);
    } else {
        static const char *const words[] = {
            [DETAILS_LOADING] = "Loading…",
            [DETAILS_READY] = "Loading…", // of the previous page
            [DETAILS_FAILED] = "Could not load the message.",
            [DETAILS_GONE] = "This check no longer exists.",
        };
        text_block(area, &y, 1, &font_md, C_MUTED, words[details->state]);
    }
    separator(area, &y);
    if (ready) {
        ago_field(area, &y, "Last checked", details->checked);
        field(area, &y, "Last result", details->result, 1);
        if (details->duration_ms >= 1000) {
            snprintf(value, sizeof(value), "%d.%d s", details->duration_ms / 1000, details->duration_ms % 1000 / 100);
        } else {
            snprintf(value, sizeof(value), "%d ms", details->duration_ms);
        }
        field(area, &y, "Response time", details->duration_ms >= 0 ? value : "", 1);
        field(area, &y, "Target", details->target, 1);
    }
    field(area, &y, "Type", check.type, 1);
    if (ready) {
        format_period(value, sizeof(value), details->period_s);
        field(area, &y, "Every", value, 1);
        field(area, &y, "Regions", details->regions, 4);
    }
    box(area, 0, y, 1, 16);
    stale_strip(root);
}
