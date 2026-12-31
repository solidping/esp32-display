#pragma once

#include "pages.h"

int checks_total(const board_t *board);
int checks_failing(const board_t *board);

// "Down · 12 min · Paris"
void incident_line(char *out, size_t size, const incident_t *incident);
void check_line(char *out, size_t size, const check_t *check);
// The first of the statuses that are neither up nor failing: "· 3 warnings". Empty without any.
void checks_note(char *out, size_t size, const board_t *board, bool with_no_data);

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

void incidents_summary(summary_t *out, const board_t *board, bool stale);
void failing_summary(summary_t *out, const board_t *board, bool stale);
// Checks without a recent result: nothing measures them any more, which says nothing about what they check.
void silent_summary(summary_t *out, const board_t *board);
