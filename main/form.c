#include "form.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"

#define LINE_SIZE 300

typedef struct {
    char *out; // NULL: only measure
    size_t length;
} body_t;

static void add(body_t *body, const void *data, size_t size)
{
    if (body->out != NULL) {
        memcpy(body->out + body->length, data, size);
    }
    body->length += size;
}

static void add_text(body_t *body, const char *text)
{
    add(body, text, strlen(text));
}

static void add_field(body_t *body, const char *name, const char *value)
{
    add_text(body, "--" FORM_BOUNDARY "\r\nContent-Disposition: form-data; name=\"");
    add_text(body, name);
    add_text(body, "\"\r\n\r\n");
    add_text(body, value);
    add_text(body, "\r\n");
}

size_t form_write(const form_t *form, char *out)
{
    body_t body = {.out = out};
    add_field(&body, "url", form->url);
    add_field(&body, "comment", form->comment);
    if (form->org != NULL && form->org[0] != '\0') {
        add_field(&body, "org", form->org);
    }
    add_field(&body, "context", form->context);
    add_text(&body, "--" FORM_BOUNDARY "\r\nContent-Disposition: form-data; name=\"screenshot\"; filename=\"screen.png\""
                    "\r\nContent-Type: image/png\r\n\r\n");
    add(&body, form->picture, form->picture_length);
    add_text(&body, "\r\n--" FORM_BOUNDARY "--\r\n");
    return body.length;
}

void form_comment(char *out, size_t size, report_reason_t reason, const char *page)
{
    static const char *const REASONS[REPORT_REASONS] = {
        [REPORT_LOOKS_WRONG] = "looks wrong",
        [REPORT_WRONG_DATA] = "wrong data",
        [REPORT_NOT_RESPONDING] = "not responding",
        [REPORT_OTHER] = "other",
    };
    snprintf(out, size, "Display: %s (%s)", REASONS[reason < REPORT_REASONS ? reason : REPORT_OTHER], page);
}

// The number of bytes of the UTF-8 character at c, 0 if it is broken: the log is cut at any byte.
static int character(const unsigned char *c, const unsigned char *end)
{
    int length = c[0] < 0x80                     ? 1
                 : c[0] >= 0xc2 && c[0] < 0xe0 ? 2
                 : (c[0] & 0xf0) == 0xe0        ? 3
                 : c[0] >= 0xf0 && c[0] < 0xf5  ? 4
                                                : 0;
    if (length == 0 || end - c < length) {
        return 0;
    }
    for (int i = 1; i < length; i++) {
        if ((c[i] & 0xc0) != 0x80) {
            return 0;
        }
    }
    return length;
}

// One line of the log: without its colours nor other control characters, and valid UTF-8.
static void clean_line(char *out, size_t size, const char *from, const char *end)
{
    const unsigned char *c = (const unsigned char *)from;
    const unsigned char *stop = (const unsigned char *)end;
    size_t length = 0;
    while (c < stop) {
        if (*c == 0x1b) { // ESC [ ... letter
            for (c += 1 + (c + 1 < stop && c[1] == '['); c < stop && !(*c >= 0x40 && *c <= 0x7e); c++) {
            }
            c += c < stop;
            continue;
        }
        int bytes = character(c, stop);
        if (length + (bytes > 0 ? bytes : 1) >= size) {
            break;
        }
        if (bytes == 0) {
            out[length++] = '?';
            c++;
        } else if (bytes == 1 && (*c < 0x20 || *c == 0x7f)) {
            if (*c == '\t') {
                out[length++] = ' ';
            }
            c++;
        } else {
            memcpy(out + length, c, bytes);
            length += bytes;
            c += bytes;
        }
    }
    out[length] = '\0';
}

static char *clean_status(const char *status)
{
    cJSON *json = cJSON_Parse(status);
    if (json == NULL) {
        return NULL; // nothing is sent rather than what should be taken out
    }
    cJSON_DeleteItemFromObjectCaseSensitive(json, "approvalCode");
    cJSON_DeleteItemFromObjectCaseSensitive(json, "network");
    char *text = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);
    return text;
}

static void add_lines(cJSON *lines, const char *log)
{
    // Back from the end to the start of the hundredth line.
    const char *start = log + strlen(log);
    while (start > log && start[-1] == '\n') {
        start--;
    }
    const char *end = start;
    for (int count = 0; start > log; start--) {
        if (start[-1] == '\n' && ++count == FORM_LOG_LINES) {
            break;
        }
    }
    while (start < end) {
        const char *next = memchr(start, '\n', end - start);
        next = next != NULL ? next : end;
        char line[LINE_SIZE];
        clean_line(line, sizeof(line), start, next);
        cJSON_AddItemToArray(lines, cJSON_CreateString(line));
        start = next + 1;
    }
}

char *form_context(const char *version, const char *board, const char *status, const char *log)
{
    char agent[100];
    snprintf(agent, sizeof(agent), "SolidPing display %s (%s)", version, board);
    cJSON *context = cJSON_CreateObject();
    cJSON_AddStringToObject(context, "userAgent", agent);
    cJSON_AddStringToObject(context, "build", version);
    cJSON_AddStringToObject(context, "viewport", "320x240");
    cJSON_AddStringToObject(context, "platform", "ESP32-S3");
    cJSON *lines = cJSON_AddArrayToObject(context, "recentErrors");
    char *clean = status != NULL ? clean_status(status) : NULL;
    cJSON_AddItemToArray(lines, cJSON_CreateString(clean != NULL ? clean : "status not available"));
    cJSON_free(clean);
    add_lines(lines, log);
    char *text = cJSON_PrintUnformatted(context);
    cJSON_Delete(context);
    return text;
}

step_t form_step(int status)
{
    return status == 201 ? STEP_DONE : status == 0 || status >= 500 ? STEP_NO_ANSWER : STEP_REFUSED;
}
