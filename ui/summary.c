// What the board says, in words: for the pages of both interfaces.
#include "summary.h"

#include <stdio.h>

int checks_total(const board_t *board)
{
    int total = 0;
    for (int i = 0; i < CHECK_STATUSES; i++) {
        total += board->checks[i];
    }
    return total;
}

int checks_failing(const board_t *board)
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
void incident_line(char *out, size_t size, const incident_t *incident)
{
    char since[24];
    bool declared = incident->kind >= KIND_CRITICAL;
    const char *where = declared ? tr(T_DECLARED) : incident->region;
    snprintf(out, size, "%s · %s%s%s", tr(incident_look(incident)->word), ui_since(since, sizeof(since), incident->started),
             where[0] != '\0' ? " · " : "", where);
}

void check_line(char *out, size_t size, const check_t *check)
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
void checks_note(char *out, size_t size, const board_t *board, bool with_no_data)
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

void incidents_summary(summary_t *out, const board_t *board, bool stale)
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

void failing_summary(summary_t *out, const board_t *board, bool stale)
{
    int total = checks_failing(board);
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
        checks_note(out->more, sizeof(out->more), board, true);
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
void silent_summary(summary_t *out, const board_t *board)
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
