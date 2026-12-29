#include "report.h"

#include <stdio.h>
#include <string.h>

#include "api.h"
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "form.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link.h"
#include "log.h"
#include "plat.h"
#include "png.h"
#include "sdkconfig.h"
#include "settings.h"
#include "state.h"
#include "status.h"
#include "ui.h"

#define WIDTH 320
#define HEIGHT 240
// Also without a sign from the link: a short outage does not cut it, and it does not run when signed out.
#define RETRY_MS 60000

static const char *TAG = "report";

typedef struct {
    unsigned round; // an older one no longer interests anyone
    report_reason_t reason;
    char page[24];
    char server[201]; // where it was made for
    uint16_t *pixels; // until the PNG is made
    char *png;
    size_t png_length;
    char *context;
} report_t;

static TaskHandle_t s_task;
static report_t *s_asked; // under the lock of the state, as s_round
static unsigned s_round;

static void free_report(report_t *report)
{
    if (report != NULL) {
        heap_caps_free(report->pixels);
        heap_caps_free(report->png);
        cJSON_free(report->context);
        heap_caps_free(report);
    }
}

// Called by the interface, which holds the lock. Does not wait.
void plat_report(report_reason_t reason)
{
    report_t *report = heap_caps_calloc(1, sizeof(*report), MALLOC_CAP_SPIRAM);
    uint16_t *pixels = heap_caps_malloc(WIDTH * HEIGHT * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    state.report_status = 0;
    if (report == NULL || pixels == NULL) {
        heap_caps_free(report);
        heap_caps_free(pixels);
        state.report = STEP_REFUSED;
    } else {
        memcpy(pixels, ui_report_picture(), WIDTH * HEIGHT * sizeof(uint16_t));
        *report = (report_t){.round = ++s_round, .reason = reason, .pixels = pixels};
        strlcpy(report->page, ui_report_page(), sizeof(report->page));
        strlcpy(report->server, settings.server, sizeof(report->server));
        free_report(s_asked);
        s_asked = report;
        state.report = STEP_RUNNING;
        xTaskNotifyGive(s_task);
    }
    state.version++;
}

void report_drop(void)
{
    s_round++;
    free_report(s_asked);
    s_asked = NULL;
    state.report = STEP_IDLE;
    xTaskNotifyGive(s_task);
}

void report_server_back(void)
{
    xTaskNotifyGive(s_task);
}

typedef struct {
    char *out; // NULL: only count
    size_t length;
} buffer_t;

static void collect(void *user, const void *data, size_t size)
{
    buffer_t *buffer = user;
    if (buffer->out != NULL) {
        memcpy(buffer->out + buffer->length, data, size);
    }
    buffer->length += size;
}

// The picture as a PNG, and the text about the display, once: they say what it was like then.
static bool prepare(report_t *report)
{
    if (report->context != NULL) {
        return true;
    }
    buffer_t png = {0};
    png_encode(report->pixels, WIDTH, HEIGHT, collect, &png);
    png.out = heap_caps_malloc(png.length, MALLOC_CAP_SPIRAM);
    char *log = heap_caps_malloc(LOG_SIZE + 1, MALLOC_CAP_SPIRAM);
    if (png.out != NULL && log != NULL) {
        png.length = 0;
        png_encode(report->pixels, WIDTH, HEIGHT, collect, &png);
        log_copy(log, LOG_SIZE + 1);
        char *status = status_json();
        report->context = form_context(plat_version(), CONFIG_DISPLAY_BOARD_ID, status, log);
        cJSON_free(status);
        report->png = png.out;
        report->png_length = png.length;
        heap_caps_free(report->pixels);
        report->pixels = NULL;
    } else {
        heap_caps_free(png.out);
    }
    heap_caps_free(log);
    return report->context != NULL;
}

// The status of the answer, 0 without one.
static int post(const report_t *report)
{
    static BIG char url[260];
    static char token[TOKEN_SIZE];
    char org[80] = "";
    state_lock();
    snprintf(url, sizeof(url), "%s/api/mgmt/report", report->server);
    // Dropped, or the server changed, while the picture was encoded: the token is not for this address.
    bool current = report->round == s_round && strcmp(report->server, settings.server) == 0;
    bool online = state.online;
    bool signed_in = state.signed_in && !state.access_lost;
    strlcpy(token, signed_in ? settings.token : "", sizeof(token));
    if (signed_in) {
        link_org(org, sizeof(org));
    }
    state_unlock();
    // Without the organization, the server would file it under its first one.
    if (!current || !online || (signed_in && org[0] == '\0')) {
        return 0;
    }

    char address[40];
    char comment[100];
    snprintf(address, sizeof(address), "esp32-display://%s", report->page);
    form_comment(comment, sizeof(comment), report->reason, report->page);
    form_t form = {
        .url = address,
        .comment = comment,
        .org = org,
        .context = report->context,
        .picture = report->png,
        .picture_length = report->png_length,
    };
    size_t length = form_write(&form, NULL);
    char *body = heap_caps_malloc(length, MALLOC_CAP_SPIRAM);
    if (body == NULL) {
        return 0;
    }
    form_write(&form, body);
    api_t api = {0};
    int status = api_post(&api, url, signed_in ? token : NULL, FORM_TYPE, body, length) ? api.status : 0;
    api_close(&api);
    heap_caps_free(body);
    memset(token, 0, sizeof(token));
    ESP_LOGI(TAG, "sent %u bytes, HTTP status %d", (unsigned)length, status);
    return status;
}

static void run(void *arg)
{
    report_t *pending = NULL;
    while (true) {
        ulTaskNotifyTake(pdTRUE, pending != NULL ? pdMS_TO_TICKS(RETRY_MS) : portMAX_DELAY);
        state_lock();
        if (s_asked != NULL) { // a new one replaces the one that waits
            free_report(pending);
            pending = s_asked;
            s_asked = NULL;
        }
        // Dropped, or made for a server that is no longer the one of the display.
        if (pending != NULL && (pending->round != s_round || strcmp(pending->server, settings.server) != 0)) {
            free_report(pending);
            pending = NULL;
        }
        state_unlock();
        if (pending == NULL) {
            continue;
        }
        int status = prepare(pending) ? post(pending) : 0;
        step_t step = form_step(status);
        state_lock();
        if (pending->round == s_round) {
            state.report = step;
            state.report_status = status;
            state_show();
        } else {
            state_unlock();
        }
        if (step != STEP_NO_ANSWER) {
            free_report(pending);
            pending = NULL;
        }
    }
}

void report_init(void)
{
    xTaskCreate(run, "report", 10240, NULL, 3, &s_task); // TLS runs on this task
}
