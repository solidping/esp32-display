#include "health.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "api.h"
#include "esp_app_desc.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "sdkconfig.h"
#include "settings.h"
#include "state.h"
#include "update.h"

#define EVERY_S (4 * 60 * 60)
#define RETRY_S (60 * 60)
#define CLOCK_IS_SET 1767225600 // 2026: it starts in 1970

static const char *TAG = "health";

// Kept beside the settings.
typedef struct {
    char version[32];
    uint32_t crashes;
} history_t;

static history_t s_history;
static int64_t s_next_us = CONFIG_DISPLAY_UPDATE_DELAY_S * 1000000LL;

static const char *start_reason(void)
{
    switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
        return "power-on";
    case ESP_RST_SW:
        return "restart"; // an update too
    case ESP_RST_PANIC:
        return "crash";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
        return "watchdog";
    case ESP_RST_BROWNOUT:
        return "brownout";
    default:
        return "unknown";
    }
}

void health_init(void)
{
    const char *version = esp_app_get_description()->version;
    const char *reason = start_reason();
    settings_load("history", &s_history, sizeof(s_history));
    if (strcmp(s_history.version, version) != 0) {
        // Another version ran before: the crash, if any, is not of this one.
        memset(&s_history, 0, sizeof(s_history));
        strlcpy(s_history.version, version, sizeof(s_history.version));
    } else if (strcmp(reason, "crash") == 0 || strcmp(reason, "watchdog") == 0) {
        s_history.crashes++;
    } else {
        return;
    }
    settings_store("history", &s_history, sizeof(s_history));
}

// A random UUID, created for the first report.
static void load_uid(char out[37])
{
    uint8_t uid[16] = {0};
    settings_load("healthUid", uid, sizeof(uid));
    if (uid[6] == 0) { // never in a UUID of version 4
        esp_fill_random(uid, sizeof(uid));
        uid[6] = (uid[6] & 0x0f) | 0x40;
        uid[8] = (uid[8] & 0x3f) | 0x80;
        settings_store("healthUid", uid, sizeof(uid));
    }
    for (int i = 0, at = 0; i < 16; i++) {
        at += sprintf(out + at, i == 4 || i == 6 || i == 8 || i == 10 ? "-%02x" : "%02x", uid[i]);
    }
}

static bool send_report(bool alpha, bool connected)
{
    static char body[640];
    static api_t api;
    char uid[37];
    char date[21];
    char given_up[32];
    time_t now = time(NULL);
    struct tm utc;
    load_uid(uid);
    strftime(date, sizeof(date), "%Y-%m-%dT%H:%M:%SZ", gmtime_r(&now, &utc));
    update_given_up(given_up);
    snprintf(body, sizeof(body),
             "{\"schemaVersion\":1,\"installUid\":\"%s\",\"date\":\"%s\",\"version\":\"%s\","
             "\"context\":{\"board\":\"" CONFIG_DISPLAY_BOARD_ID "\",\"channel\":\"%s\",\"startReason\":\"%s\","
             "\"connected\":%s,\"givenUp\":\"%s\"},"
             "\"metrics\":{\"uptimeSeconds\":%" PRId64 ",\"crashes\":%" PRIu32 ",\"installs\":%d,"
             "\"lowestFreeMemory\":%" PRIu32 "}}",
             uid, date, s_history.version, alpha ? "alpha" : "stable", start_reason(), connected ? "true" : "false", given_up,
             esp_timer_get_time() / 1000000, s_history.crashes, update_tries(s_history.version),
             (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    bool answered = api_post(&api, CONFIG_DISPLAY_HEALTH_URL, NULL, "application/json", body, strlen(body));
    api_close(&api);
    if (!answered) {
        return false;
    }
    if (api.status / 100 != 2) {
        ESP_LOGW(TAG, "refused, HTTP status %d", api.status);
        return false;
    }
    ESP_LOGI(TAG, "sent");
    return true;
}

void health_tick(void)
{
    if (esp_timer_get_time() < s_next_us || update_is_on_trial() || time(NULL) < CLOCK_IS_SET) {
        return;
    }
    state_lock();
    bool due = state.update.health && state.online;
    bool alpha = state.update.alpha;
    bool connected = state.link == LINK_LIVE || state.link == LINK_POLLING;
    state_unlock();
    if (due) {
        s_next_us = (send_report(alpha, connected) ? EVERY_S : RETRY_S) * 1000000LL + esp_timer_get_time();
    }
}
