// Runs on the computer: `make test-unit`.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "chime.h"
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
    static const int seconds_x10[] = {[CHIME_SIGNATURE] = 36, [CHIME_DOWN] = 18, [CHIME_DEGRADED] = 15};
    for (chime_t sound = CHIME_SIGNATURE; sound <= CHIME_DEGRADED; sound++) {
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

int main(void)
{
    test_chime();
    test_text();
    test_ring();
    test_parse();
    test_url();
    puts("unit tests: ok");
}
