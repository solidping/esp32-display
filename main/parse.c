#include "parse.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "text.h"

static const cJSON *child(const cJSON *item, const char *path)
{
    char name[32];
    while (item != NULL && *path != '\0') {
        size_t len = strcspn(path, ".");
        snprintf(name, sizeof(name), "%.*s", (int)len, path);
        item = cJSON_GetObjectItemCaseSensitive(item, name);
        path += len + (path[len] == '.');
    }
    return item;
}

static const char *string(const cJSON *item, const char *path)
{
    const char *value = cJSON_GetStringValue(child(item, path));
    return value != NULL ? value : "";
}

static int number(const cJSON *item, const char *path, int missing)
{
    const cJSON *value = child(item, path);
    return cJSON_IsNumber(value) ? value->valueint : missing;
}

int64_t parse_time(const char *iso)
{
    int year, month, day, hour, minute, second;
    if (sscanf(iso, "%4d-%2d-%2dT%2d:%2d:%2d", &year, &month, &day, &hour, &minute, &second) != 6) {
        return 0;
    }
    // Days since 1970, with years that start in March: the leap day is then the last one.
    year -= month <= 2;
    int64_t days = year * 365LL + year / 4 - year / 100 + year / 400 + (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 +
                   day - 1 - 719468;
    return days * 86400 + hour * 3600 + minute * 60 + second;
}

static incident_kind_t kind_of(const cJSON *incident)
{
    static const struct {
        const char *path;
        const char *value;
        incident_kind_t kind;
    } kinds[] = {
        {"severity", "critical", KIND_CRITICAL}, {"severity", "major", KIND_MAJOR}, {"severity", "minor", KIND_MINOR},
        {"kind", "degraded", KIND_DEGRADED},     {"kind", "slo_burn", KIND_SLO_BURN},
    };
    bool declared = strcmp(string(incident, "source"), "declared") == 0;
    for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++) {
        if (declared == (i < 3) && strcmp(string(incident, kinds[i].path), kinds[i].value) == 0) {
            return kinds[i].kind;
        }
    }
    return declared ? KIND_MAJOR : KIND_DOWN;
}

static void read_incident(const cJSON *item, incident_t *out)
{
    memset(out, 0, sizeof(*out));
    const char *name = string(item, "checkName");
    snprintf(out->uid, sizeof(out->uid), "%s", string(item, "uid"));
    out->number = number(item, "number", 0);
    out->kind = kind_of(item);
    text_clean(out->name, sizeof(out->name), name[0] != '\0' ? name : string(item, "title"));
    text_clean(out->region, sizeof(out->region), string(item, "details.first_result.region"));
    text_clean(out->reason, sizeof(out->reason), string(item, "details.failure_reason"));
    out->failures = number(item, "failureCount", 0);
    out->started = parse_time(string(item, "startedAt"));
    out->acknowledged = parse_time(string(item, "acknowledgedAt"));
    out->escalated = parse_time(string(item, "escalatedAt"));
}

// The pages of the API: {"data": [...], "pagination": {"total": 12}}
static const cJSON *data_of(const cJSON *page)
{
    const cJSON *data = child(page, "data");
    return cJSON_IsArray(data) ? data : NULL;
}

static bool goes_before(const incident_t *a, const incident_t *b)
{
    if ((a->acknowledged == 0) != (b->acknowledged == 0)) {
        return a->acknowledged == 0;
    }
    return a->started != b->started ? a->started > b->started : a->number > b->number;
}

bool parse_incidents(const char *json, board_t *board)
{
    cJSON *page = cJSON_Parse(json);
    const cJSON *data = data_of(page);
    if (data != NULL) {
        static BIG incident_t incident;
        int count = 0;
        const cJSON *item;
        cJSON_ArrayForEach(item, data) {
            if (count == LISTED_MAX) {
                break;
            }
            read_incident(item, &incident);
            int at = count++;
            while (at > 0 && goes_before(&incident, &board->incidents[at - 1])) {
                board->incidents[at] = board->incidents[at - 1];
                at--;
            }
            board->incidents[at] = incident;
        }
        board->incidents_count = count;
        board->incidents_total = number(page, "pagination.total", count);
    }
    cJSON_Delete(page);
    return data != NULL;
}

static check_status_t status_of(const cJSON *check)
{
    static const char *const names[] = {
        [CHECK_DOWN] = "down",       [CHECK_DEGRADED] = "degraded", [CHECK_VALIDATING] = "validating",
        [CHECK_WARNING] = "warning", [CHECK_NO_DATA] = "stale",     [CHECK_UP] = "up",
    };
    for (int i = 0; i < CHECK_STATUSES; i++) {
        if (strcmp(string(check, "status"), names[i]) == 0) {
            return i;
        }
    }
    return CHECK_NO_DATA;
}

static void read_place(const cJSON *check, char *out, size_t size)
{
    const char *agent = string(check, "agent.name");
    const cJSON *regions = child(check, "regions");
    const char *region = cJSON_GetStringValue(cJSON_GetArrayItem(regions, 0));
    text_clean(out, size, agent[0] != '\0' ? agent : cJSON_GetArraySize(regions) == 1 && region != NULL ? region : "");
}

static void read_check(const cJSON *item, check_t *out)
{
    memset(out, 0, sizeof(*out));
    snprintf(out->uid, sizeof(out->uid), "%s", string(item, "uid"));
    out->status = status_of(item);
    text_clean(out->name, sizeof(out->name), string(item, "name"));
    text_clean(out->type, sizeof(out->type), string(item, "type"));
    read_place(item, out->place, sizeof(out->place));
    out->since = parse_time(string(item, "statusChangedAt"));
    if (out->status == CHECK_NO_DATA) {
        // The server notices the silence some time after it starts.
        const char *last = string(item, "lastResultAt");
        int64_t start = parse_time(last[0] != '\0' ? last : string(item, "createdAt"));
        out->since = start != 0 ? start : out->since;
    }
}

// Fills one of the two lists of checks, sorted by status, and counts from it the statuses from first to last.
static bool read_checks(const char *json, board_t *board, check_t *list, int *list_count, check_status_t first,
                        check_status_t last)
{
    cJSON *page = cJSON_Parse(json);
    const cJSON *data = data_of(page);
    if (data != NULL) {
        int count = 0;
        for (check_status_t status = first; status <= last; status++) {
            board->checks[status] = 0;
            const cJSON *item;
            cJSON_ArrayForEach(item, data) {
                if (count < LISTED_MAX && status_of(item) == status) {
                    read_check(item, &list[count++]);
                    board->checks[status]++;
                }
            }
        }
        *list_count = count;
    }
    cJSON_Delete(page);
    return data != NULL;
}

// Counts the checks that did not fit in a list: they have the status of the last one that did.
static void count_missing(const char *json, board_t *board, const check_t *list, int list_count)
{
    int missing = parse_total(json) - list_count;
    if (missing > 0 && list_count > 0) {
        board->checks[list[list_count - 1].status] += missing;
    }
}

bool parse_failing(const char *json, board_t *board)
{
    if (!read_checks(json, board, board->failing, &board->failing_count, CHECK_DOWN, CHECK_DEGRADED)) {
        return false;
    }
    count_missing(json, board, board->failing, board->failing_count); // the server sends those that are down first
    return true;
}

bool parse_silent(const char *json, board_t *board)
{
    if (!read_checks(json, board, board->silent, &board->silent_count, CHECK_NO_DATA, CHECK_NO_DATA)) {
        return false;
    }
    count_missing(json, board, board->silent, board->silent_count);
    return true;
}

bool parse_others(const char *json, board_t *board)
{
    return read_checks(json, board, board->others, &board->others_count, CHECK_VALIDATING, CHECK_WARNING);
}

static void read_regions(const cJSON *check, char *out, size_t size)
{
    size_t used = 0;
    out[0] = '\0';
    const cJSON *item;
    cJSON_ArrayForEach(item, child(check, "regions")) {
        if (cJSON_IsString(item) && used < size) {
            used += snprintf(out + used, size - used, "%s%s", used > 0 ? ", " : "", item->valuestring);
        }
    }
}

// The last result says what happened in one of several places, depending on the type of the check.
static void read_message(const cJSON *check, char *out, size_t size)
{
    const char *message = string(check, "lastResult.output.error");
    if (message[0] == '\0') {
        message = string(check, "lastResult.output.message");
    }
    int code = number(check, "lastResult.output.status_code", 0);
    if (message[0] == '\0' && code > 0) {
        snprintf(out, size, "HTTP %d", code);
    } else {
        text_clean(out, size, message);
    }
}

bool parse_check(const char *json, check_details_t *details)
{
    cJSON *check = cJSON_Parse(json);
    bool valid = string(check, "uid")[0] != '\0';
    if (valid) {
        read_check(check, &details->check);
        read_message(check, details->message, sizeof(details->message));
        text_clean(details->result, sizeof(details->result), string(check, "lastResult.status"));
        if (details->result[0] >= 'a' && details->result[0] <= 'z') {
            details->result[0] -= 'a' - 'A';
        }
        text_clean(details->target, sizeof(details->target), string(check, "targetHost"));
        read_regions(check, details->regions, sizeof(details->regions));
        text_clean(details->agent, sizeof(details->agent), string(check, "agent.name"));
        text_clean(details->agent_status, sizeof(details->agent_status), string(check, "agent.status"));
        details->checked = parse_time(string(check, "lastResultAt"));
        details->duration_ms = number(check, "lastResult.durationMs", -1);
        int hours, minutes, seconds;
        details->period_s = sscanf(string(check, "period"), "%d:%d:%d", &hours, &minutes, &seconds) == 3
                                ? hours * 3600 + minutes * 60 + seconds
                                : 0;
        details->state = DETAILS_READY;
    }
    cJSON_Delete(check);
    return valid;
}

int parse_total(const char *json)
{
    cJSON *page = cJSON_Parse(json);
    int total = number(page, "pagination.total", -1);
    cJSON_Delete(page);
    return total;
}

bool parse_text(const char *json, const char *path, char *out, size_t size)
{
    cJSON *root = cJSON_Parse(json);
    const char *value = string(root, path);
    bool fits = value[0] != '\0' && strlen(value) < size;
    if (fits) {
        strcpy(out, value);
    }
    cJSON_Delete(root);
    return fits;
}
