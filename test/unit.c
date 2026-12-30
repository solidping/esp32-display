// Runs on the computer: `make test-unit`.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "chime.h"
#include "form.h"
#include "lang.h"
#include "parse.h"
#include "ring.h"
#include "text.h"
#include "url.h"

static void test_text(void)
{
    char out[16];
    text_clean(out, sizeof(out), "Café 🔥 ok");
    assert(strstr(out, "Café") == out && strchr(out, '?') == NULL);
    text_clean(out, 5, "abcé"); // never half a letter
    assert(strcmp(out, "abc") == 0);
    assert(strcmp(text_duration(out, sizeof(out), 59), "<1 min") == 0);
    assert(strcmp(text_duration(out, sizeof(out), 185 * 60), "3 h 5 min") == 0);
    assert(strcmp(text_duration(out, sizeof(out), 52 * 3600), "2 d 4 h") == 0);
    assert(strcmp(text_duration(out, sizeof(out), 16 * 86400 + 5000), "16 d") == 0);
    assert(strcmp(text_count(out, sizeof(out), 999), "999") == 0);
    assert(strcmp(text_count(out, sizeof(out), 1204), "1k+") == 0);
    assert(strcmp(text_count(out, sizeof(out), 50000), "9k+") == 0);
}

// The formats of a text, in order: "%s%d". Those of each form of a plural must be the same.
static void formats(char *out, const char *text)
{
    for (; *text != '\0'; text++) {
        if (*text == '%') {
            *out++ = *text++;
            *out++ = *text;
        }
    }
    *out = '\0';
}

static void test_languages(void)
{
    char out[300], english[30], other[30], form[100];
    for (text_id_t id = 0; id < TEXTS; id++) {
        for (int language = 0; language < LANGUAGES; language++) {
            lang_set(LANG_ENGLISH);
            formats(english, tr(id));
            bool counted = strchr(tr(id), '|') != NULL;
            lang_set(language);
            const char *text = tr(id);
            text_clean(out, sizeof(out), text);
            if (strcmp(out, text) != 0) {
                printf("%s: a character that the fonts do not have, or a space too many: %s\n", lang_name(language), text);
                abort();
            }
            formats(other, text);
            if (strchr(text, '|') == NULL && !counted && strcmp(english, other) != 0) {
                printf("%s: not the formats of the English text: %s\n", lang_name(language), text);
                abort();
            }
            // A plural has at most one number, whatever its forms.
            for (const char *start = text; (counted || strchr(text, '|') != NULL) && start != NULL;) {
                snprintf(form, sizeof(form), "%.*s", (int)strcspn(start, "|"), start);
                formats(other, form);
                assert(strlen(form) < 64 && (other[0] == '\0' || strcmp(other, "%d") == 0));
                start = strchr(start, '|') != NULL ? strchr(start, '|') + 1 : NULL;
            }
        }
    }

    lang_set(LANG_ENGLISH);
    assert(strcmp(tr_count(out, sizeof(out), T_N_CHECKS_UP, 0), "0 checks up") == 0);
    assert(strcmp(tr_count(out, sizeof(out), T_N_CHECKS_UP, 1), "1 check up") == 0);
    assert(strcmp(tr_count(out, sizeof(out), T_NEW_INCIDENTS, 1), "New incident") == 0);
    lang_set(LANG_FRENCH);
    assert(strcmp(tr_count(out, sizeof(out), T_N_CHECKS_UP, 0), "0 sonde OK") == 0);
    assert(strcmp(text_duration(out, sizeof(out), 52 * 3600), "2 j 4 h") == 0);
    lang_set(LANG_POLISH);
    static const struct {
        int count;
        const char *text;
    } polish[] = {{1, "1 kontrola OK"},   {3, "3 kontrole OK"},   {5, "5 kontroli OK"},    {12, "12 kontroli OK"},
                  {21, "21 kontroli OK"}, {22, "22 kontrole OK"}, {112, "112 kontroli OK"}, {0, "0 kontroli OK"}};
    for (size_t i = 0; i < sizeof(polish) / sizeof(polish[0]); i++) {
        assert(strcmp(tr_count(out, sizeof(out), T_N_CHECKS_UP, polish[i].count), polish[i].text) == 0);
    }
    lang_set(LANGUAGES); // saved by a newer firmware
    assert(strcmp(tr(T_NETWORK), "Network") == 0);
}

static void set_incidents(board_t *board, int count, const int *numbers)
{
    memset(board, 0, sizeof(*board));
    board->incidents_total = board->incidents_count = count;
    for (int i = 0; i < count; i++) {
        board->incidents[i].number = numbers[i];
        snprintf(board->incidents[i].uid, UID_SIZE, "i%d", numbers[i]);
    }
}

static void test_ring(void)
{
    static ring_t ring;
    static board_t board;
    static news_t news;
    static incident_t resolved;
    set_incidents(&board, 2, (int[]){4, 2});
    assert(ring_update(&ring, &board, &news) == 0); // the first board never rings
    assert(ring_update(&ring, &board, &news) == 0);
    set_incidents(&board, 4, (int[]){6, 5, 4, 2});
    assert(ring_update(&ring, &board, &news) == 2 && !news.reopened && news.list[0].number == 6);
    set_incidents(&board, 3, (int[]){6, 4, 2});
    assert(ring_refresh(&news, &board, &resolved) && resolved.number == 5 && news.count == 1);
    assert(ring_update(&ring, &board, &news) == 0); // a resolved incident does not ring
    set_incidents(&board, 4, (int[]){6, 5, 4, 2});
    assert(ring_update(&ring, &board, &news) == 1 && news.reopened && news.list[0].number == 5);
}

static void test_parse(void)
{
    static board_t board;
    static check_details_t details;
    char text[32];
    assert(parse_incidents(
        "{\"data\":["
        "{\"uid\":\"a\",\"number\":7,\"checkName\":\"Checkout API\",\"kind\":\"check\",\"source\":\"check\","
        "\"startedAt\":\"2026-12-24T15:53:05.75Z\",\"failureCount\":3,"
        "\"details\":{\"failure_reason\":\"refused\",\"first_result\":{\"region\":\"eu-west\"}}},"
        "{\"uid\":\"b\",\"number\":8,\"title\":\"Payments\",\"kind\":\"check\",\"source\":\"declared\","
        "\"severity\":\"minor\",\"startedAt\":\"2026-12-24T15:54:05Z\",\"acknowledgedAt\":null},"
        "{\"uid\":\"c\",\"number\":9,\"checkName\":\"Old\",\"kind\":\"degraded\",\"source\":\"check\","
        "\"startedAt\":\"2026-12-24T15:55:05Z\",\"acknowledgedAt\":\"2026-12-24T15:56:05Z\"}],"
        "\"pagination\":{\"total\":61}}",
        &board));
    assert(board.incidents_total == 61 && board.incidents_count == 3);
    const incident_t *incident = &board.incidents[1];
    assert(incident->number == 7 && incident->kind == KIND_DOWN && incident->failures == 3);
    assert(strcmp(incident->reason, "refused") == 0 && strcmp(incident->region, "eu-west") == 0);
    assert(board.incidents[0].kind == KIND_MINOR && strcmp(board.incidents[0].name, "Payments") == 0);
    assert(board.incidents[2].kind == KIND_DEGRADED && board.incidents[2].acknowledged > 0); // acknowledged ones last

    assert(!parse_incidents("<html>", &board) && !parse_incidents("{\"data\":3}", &board));
    assert(board.incidents_count == 3); // untouched
    assert(!parse_check("[]", &details));

    static const char silent[] =
        "{\"data\":["
        "{\"uid\":\"d\",\"name\":\"Backup\",\"type\":\"ssh\",\"status\":\"stale\",\"regions\":[\"@acme/office\"],"
        "\"agent\":{\"uid\":\"g\",\"name\":\"Paris-1\",\"status\":\"offline\"},"
        "\"lastResultAt\":\"2026-12-24T15:53:05Z\",\"statusChangedAt\":\"2026-12-24T16:10:00Z\"},"
        "{\"uid\":\"e\",\"name\":\"New\",\"type\":\"http\",\"status\":\"stale\",\"regions\":[\"paris\"],"
        "\"createdAt\":\"2026-12-24T15:53:05Z\",\"statusChangedAt\":\"2026-12-24T16:10:00Z\"},"
        "{\"uid\":\"f\",\"name\":\"Two\",\"type\":\"http\",\"status\":\"stale\",\"regions\":[\"paris\",\"tokyo\"]}],"
        "\"pagination\":{\"total\":60}}";
    assert(parse_silent(silent, &board) && board.silent_count == 3 && board.checks[CHECK_NO_DATA] == 60);
    assert(strcmp(board.silent[0].place, "Paris-1") == 0 && strcmp(board.silent[1].place, "paris") == 0);
    assert(board.silent[2].place[0] == '\0');
    assert(board.silent[0].since == 1798127585 && board.silent[1].since == 1798127585); // not when it was noticed
    assert(parse_check("{\"uid\":\"d\",\"status\":\"stale\",\"period\":\"00:05:00\","
                       "\"agent\":{\"name\":\"Paris-1\",\"status\":\"offline\"}}",
                       &details));
    assert(strcmp(details.agent, "Paris-1") == 0 && strcmp(details.agent_status, "offline") == 0);
    assert(details.period_s == 300);
    assert(parse_total("{\"pagination\":{\"total\":12}}") == 12 && parse_total("{}") == -1);
    assert(parse_text("{\"a\":{\"b\":\"c\"}}", "a.b", text, sizeof(text)) && strcmp(text, "c") == 0);
    assert(!parse_text("{\"a\":{\"b\":\"longer than two\"}}", "a.b", text, 2));
    assert(parse_time("2026-12-24T15:53:05.75Z") == 1798127585 && parse_time("yesterday") == 0);
}

static void test_url(void)
{
    url_t url;
    assert(url_split("HTTPS://status.acme.com:8443/d/orgs?x=1", &url));
    assert(strcmp(url.scheme, "https") == 0 && strcmp(url.host, "status.acme.com") == 0 && url.port == 8443);
    assert(strcmp(url.path, "/d/orgs?x=1") == 0);
    assert(!url_split("status.acme.com", &url));
}

static void test_chime(void)
{
    static const int seconds_x10[] = {[CHIME_SIGNATURE] = 36, [CHIME_DOWN] = 18, [CHIME_DEGRADED] = 15, [CHIME_LOST] = 24};
    for (chime_t sound = CHIME_SIGNATURE; sound <= CHIME_LOST; sound++) {
        static chime_state_t chime;
        int16_t block[100];
        int samples = 0, peak = 0;
        bool more = true;
        chime_start(&chime, sound);
        while (more) {
            more = chime_render(&chime, block, 100);
            samples += 100;
            for (int i = 0; i < 100; i++) {
                peak = abs(block[i]) > peak ? abs(block[i]) : peak;
            }
        }
        assert(samples == seconds_x10[sound] * CHIME_RATE / 10);
        assert(peak > 12000 && peak < 32767); // loud, never clipped
        assert(abs(block[99]) < 50);          // ends without a click
        chime_render(&chime, block, 100);
        assert(block[0] == 0 && block[99] == 0);
    }
}

// The text of the line `index` of recentErrors.
static const char *error_line(const cJSON *context, int index)
{
    return cJSON_GetStringValue(cJSON_GetArrayItem(cJSON_GetObjectItem(context, "recentErrors"), index));
}

static void test_context(void)
{
    static const char status[] = "{\"version\":\"1.0.0\",\"network\":\"acme-office\",\"approvalCode\":\"K7QF-2MXP\","
                                 "\"server\":\"https://solidping.io\"}";
    // Colours, quotes, a backslash, a CRLF, and characters cut at both ends, as the ring of the log does.
    static const char log[] = "\xa9 cut\n\x1b[0;32mI (1) wifi: \"acme\" \\ ok\x1b[0m\r\nCaf\xc3\xa9\t!\nhalf \xe2\x82\n";
    char *text = form_context("1.0.0", "fnk0104", status, log);
    cJSON *context = cJSON_Parse(text);
    assert(context != NULL);
    const char *agent = cJSON_GetStringValue(cJSON_GetObjectItem(context, "userAgent"));
    assert(strcmp(agent, "SolidPing display 1.0.0 (fnk0104)") == 0);
    assert(strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(context, "build")), "1.0.0") == 0);
    assert(strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(context, "viewport")), "320x240") == 0);
    assert(strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(context, "platform")), "ESP32-S3") == 0);
    assert(strstr(text, "K7QF") == NULL && strstr(text, "acme-office") == NULL && strstr(text, "approvalCode") == NULL &&
           strstr(text, "\"network\"") == NULL);
    assert(strstr(error_line(context, 0), "https://solidping.io") != NULL);
    assert(strcmp(error_line(context, 1), "? cut") == 0);
    assert(strcmp(error_line(context, 2), "I (1) wifi: \"acme\" \\ ok") == 0);
    assert(strcmp(error_line(context, 3), "Caf\xc3\xa9 !") == 0);
    assert(strcmp(error_line(context, 4), "half ??") == 0);
    assert(cJSON_GetArraySize(cJSON_GetObjectItem(context, "recentErrors")) == 5);
    cJSON_Delete(context);
    cJSON_free(text);

    static char many[4000];
    size_t length = 0;
    for (int i = 0; i < 150; i++) {
        length += snprintf(many + length, sizeof(many) - length, "line %d\n", i);
    }
    text = form_context("1.0.0", "qemu", "not JSON", many);
    context = cJSON_Parse(text);
    assert(cJSON_GetArraySize(cJSON_GetObjectItem(context, "recentErrors")) == 101);
    assert(strcmp(error_line(context, 0), "status not available") == 0);
    assert(strcmp(error_line(context, 1), "line 50") == 0 && strcmp(error_line(context, 100), "line 149") == 0);
    cJSON_Delete(context);
    cJSON_free(text);
}

static void test_form(void)
{
    static char body[2000];
    static const char picture[] = {'\x89', 'P', 'N', 'G', '\0', '\r', '\n'};
    char comment[100];
    form_comment(comment, sizeof(comment), REPORT_LOOKS_WRONG, "incidents");
    assert(strcmp(comment, "Display: looks wrong (incidents)") == 0);
    form_comment(comment, sizeof(comment), REPORT_NOT_RESPONDING, "check");
    assert(strcmp(comment, "Display: not responding (check)") == 0);

    form_t form = {
        .url = "esp32-display://incidents",
        .comment = comment,
        .org = "acme",
        .context = "{\"a\":\"b\"}",
        .picture = picture,
        .picture_length = sizeof(picture),
    };
    size_t length = form_write(&form, NULL);
    assert(length < sizeof(body) && form_write(&form, body) == length);
    static const char start[] = "--" FORM_BOUNDARY "\r\nContent-Disposition: form-data; name=\"url\"\r\n\r\n"
                                "esp32-display://incidents\r\n--" FORM_BOUNDARY "\r\n";
    static const char end[] = "name=\"screenshot\"; filename=\"screen.png\"\r\nContent-Type: image/png\r\n\r\n"
                              "\x89PNG\0\r\n\r\n--" FORM_BOUNDARY "--\r\n";
    assert(memcmp(body, start, sizeof(start) - 1) == 0);
    assert(memcmp(body + length - (sizeof(end) - 1), end, sizeof(end) - 1) == 0);
    assert(strstr(body, "name=\"org\"\r\n\r\nacme\r\n") != NULL);
    assert(strstr(body, "name=\"context\"\r\n\r\n{\"a\":\"b\"}\r\n") != NULL);
    form.org = ""; // not signed in
    memset(body, 0, sizeof(body));
    form_write(&form, body);
    assert(strstr(body, "name=\"org\"") == NULL);

    assert(form_step(201) == STEP_DONE);
    assert(form_step(0) == STEP_NO_ANSWER && form_step(500) == STEP_NO_ANSWER && form_step(503) == STEP_NO_ANSWER);
    assert(form_step(404) == STEP_REFUSED && form_step(429) == STEP_REFUSED && form_step(413) == STEP_REFUSED);
    assert(form_step(200) == STEP_REFUSED && form_step(301) == STEP_REFUSED && form_step(400) == STEP_REFUSED);
}

int main(void)
{
    test_context();
    test_form();
    test_chime();
    test_text();
    test_languages();
    test_ring();
    test_parse();
    test_url();
    puts("unit tests: ok");
}
