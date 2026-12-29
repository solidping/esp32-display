#pragma once

#include <stddef.h>

#include "plat.h"

// What a report of a problem is made of: POST /api/mgmt/report. Text only, no hardware: test/unit.c builds it too.

#define FORM_BOUNDARY "solidping-display-7f3a9c1e5b2d4860"
#define FORM_TYPE "multipart/form-data; boundary=" FORM_BOUNDARY
#define FORM_LOG_LINES 100

typedef struct {
    const char *url;     // esp32-display://{page}
    const char *comment; // the title of the issue
    const char *org;     // slug. NULL or empty: not signed in.
    const char *context; // JSON
    const void *picture; // a PNG
    size_t picture_length;
} form_t;

// Writes the body to out, which may be NULL to measure it. Returns its length.
size_t form_write(const form_t *form, char *out);

// "Display: looks wrong (incidents)".
void form_comment(char *out, size_t size, report_reason_t reason, const char *page);

// The JSON of the field "context", to be freed with cJSON_free. status is status_json: it is the first line of the
// errors, without the approval code and the name of the Wi-Fi. The last lines of the log follow. NULL: no memory.
char *form_context(const char *version, const char *board, const char *status, const char *log);

// The answer of the server, 0 without one: STEP_DONE, STEP_NO_ANSWER (try again later) or STEP_REFUSED.
step_t form_step(int status);
