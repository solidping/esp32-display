#include "setup.h"

#include <stdio.h>
#include <string.h>

#include "api.h"
#include "cJSON.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "link.h"
#include "parse.h"
#include "plat.h"
#include "report.h"
#include "settings.h"
#include "state.h"
#include "url.h"
#include "wifi.h"

#define GRANT "urn:ietf:params:oauth:grant-type:device_code"

static const char *TAG = "setup";

typedef enum { ASK_SCAN, ASK_JOIN, ASK_SERVER, ASK_ACCESS } ask_t;

typedef struct {
    ask_t ask;
    unsigned round; // of what is asked: an answer to an older one no longer interests anyone
    char text[201]; // network or address
    char password[65];
} request_t;

static QueueHandle_t s_requests;
static volatile unsigned s_rounds[4]; // one per ask_t
static api_t s_api;

typedef struct {
    unsigned round;
    char code[128]; // empty: no approval is waited for
    int interval_s;
} approval_t;

static approval_t s_approval;

// The lock is held by the callers of plat_*, and by finish().
static bool is_current(ask_t ask, unsigned round)
{
    return s_rounds[ask] == round;
}

static void request(ask_t ask, step_t *step, const char *text, const char *password)
{
    request_t request = {.ask = ask, .round = ++s_rounds[ask]};
    strlcpy(request.text, text, sizeof(request.text));
    strlcpy(request.password, password, sizeof(request.password));
    *step = STEP_RUNNING;
    if (xQueueSend(s_requests, &request, 0) != pdTRUE) {
        *step = STEP_NO_ANSWER;
    }
}

void plat_scan(void)
{
    request(ASK_SCAN, &state.scan, "", "");
}

void plat_join(const char *ssid, const char *password)
{
    request(ASK_JOIN, &state.join, ssid, password);
}

void plat_join_cancel(void)
{
    s_rounds[ASK_JOIN]++;
    wifi_join_cancel();
}

void plat_check_server(const char *url)
{
    request(ASK_SERVER, &state.server_check, url, "");
}

void plat_ask_access(void)
{
    state.approval_code[0] = '\0';
    request(ASK_ACCESS, &state.approval, "", "");
}

void plat_ask_access_cancel(void)
{
    s_rounds[ASK_ACCESS]++;
}

void plat_sign_out(void)
{
    state.signed_in = state.access_lost = false;
    link_reset();
    report_drop();
    settings.token[0] = '\0';
    settings_save();
}

static void scan(void)
{
    static network_t networks[NETWORKS_MAX];
    int count = (int)wifi_scan(networks, NETWORKS_MAX);
    state_lock();
    memcpy(state.networks, networks, sizeof(networks));
    state.networks_count = count;
    state.scan = STEP_DONE;
    bool offline = !state.online && settings.ssid[0] != '\0' && !state.hotspot; // which stays on its channel
    static settings_t copy;
    copy = settings;
    state_show();
    if (offline) { // the scan stopped the attempts to join the known network
        wifi_join_forever(copy.ssid, copy.password);
    }
}

static void join(const request_t *request)
{
    wifi_result_t result = wifi_join(request->text, request->password);
    ESP_LOGI(TAG, "join: result %d", result);
    static settings_t known;
    state_lock();
    bool wanted = is_current(ASK_JOIN, request->round);
    if (wanted && result == WIFI_JOINED) {
        strlcpy(settings.ssid, request->text, sizeof(settings.ssid));
        strlcpy(settings.password, request->password, sizeof(settings.password));
        settings_save();
        strlcpy(state.ssid, request->text, sizeof(state.ssid));
        state.online = wifi_is_online(&state.rssi, state.address);
    }
    if (wanted) {
        state.join = result == WIFI_JOINED ? STEP_DONE : result == WIFI_WRONG_PASSWORD ? STEP_REFUSED : STEP_NO_ANSWER;
    }
    known = settings;
    bool hotspot = state.hotspot;
    state_show();
    if ((!wanted || result != WIFI_JOINED) && known.ssid[0] != '\0' && !hotspot) { // the previous network still works
        wifi_join_forever(known.ssid, known.password);
    }
}

static void check_server(const request_t *request)
{
    char url[300];
    char server[sizeof(state.server)];
    char version[sizeof(state.server_version)] = "";
    // What was typed can be the address of any page of the server.
    url_t typed;
    int length = url_split(request->text, &typed) ? (int)(typed.path - request->text) : (int)strlen(request->text);
    snprintf(url, sizeof(url), "%.*s/api/mgmt/version", length, request->text);
    step_t step = STEP_NO_ANSWER;
    if (api_request(&s_api, url, NULL, NULL)) {
        bool found = s_api.status == 200 && parse_text(s_api.body, "version", version, sizeof(version)) &&
                     api_origin(&s_api, server, sizeof(server)); // a redirect from http to https is for good
        step = found ? STEP_DONE : STEP_REFUSED;
    }
    api_close(&s_api);
    state_lock();
    if (is_current(ASK_SERVER, request->round)) {
        if (step == STEP_DONE) {
            strlcpy(state.server, server, sizeof(state.server));
            strlcpy(state.server_version, version, sizeof(state.server_version));
            strlcpy(settings.server, server, sizeof(settings.server));
            settings_save();
        }
        state.server_check = step;
    }
    state_show();
}

static bool is_loopback(const char *host)
{
    return strcmp(host, "localhost") == 0 || strncmp(host, "127.", 4) == 0;
}

// A server that was not told its address says localhost: a phone needs the address the display uses.
static void reachable(char *out, size_t size, const char *link, const char *server)
{
    url_t link_url;
    url_t server_url;
    if (url_split(link, &link_url) && url_split(server, &server_url) && is_loopback(link_url.host) &&
        !is_loopback(server_url.host)) {
        snprintf(out, size, "%s%s", server, link_url.path);
    } else {
        strlcpy(out, link, size);
    }
}

static void api_url(char *out, size_t size, const char *path)
{
    state_lock();
    snprintf(out, size, "%s%s", settings.server, path);
    state_unlock();
}

static void ask_access(unsigned round)
{
    static char url[300];
    static char link[300];
    static char server[201];
    state_lock();
    strlcpy(server, settings.server, sizeof(server));
    state_unlock();
    api_url(url, sizeof(url), "/api/v1/auth/device");
    s_approval = (approval_t){.round = round};
    char code[16] = "";
    bool asked = api_request(&s_api, url, NULL, "{\"clientName\":\"SolidPing display\"}") && s_api.status == 200 &&
                 parse_text(s_api.body, "device_code", s_approval.code, sizeof(s_approval.code)) &&
                 parse_text(s_api.body, "user_code", code, sizeof(code));
    state_lock();
    if (is_current(ASK_ACCESS, round)) {
        if (asked) {
            strlcpy(state.approval_code, code, sizeof(state.approval_code));
            parse_text(s_api.body, "verification_uri", link, sizeof(link));
            reachable(state.approval_url, sizeof(state.approval_url), link, server);
            parse_text(s_api.body, "verification_uri_complete", link, sizeof(link));
            reachable(state.approval_link, sizeof(state.approval_link), link, server);
        }
        state.approval = asked ? STEP_RUNNING : STEP_NO_ANSWER;
    }
    state_show();
    cJSON *answer = asked ? cJSON_Parse(s_api.body) : NULL;
    double interval = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(answer, "interval"));
    s_approval.interval_s = interval >= 1 && interval <= 60 ? (int)interval : 5;
    cJSON_Delete(answer);
    if (!asked) {
        s_approval.code[0] = '\0';
    }
}

static void approved(void)
{
    char token[TOKEN_SIZE];
    bool valid = parse_text(s_api.body, "access_token", token, sizeof(token));
    state_lock();
    if (is_current(ASK_ACCESS, s_approval.round)) {
        if (valid) {
            strlcpy(settings.token, token, sizeof(settings.token));
            settings_save();
            link_reset();
            state.signed_in = true;
            state.access_lost = false;
        }
        state.approval = valid ? STEP_DONE : STEP_NO_ANSWER;
    }
    state_show();
    memset(token, 0, sizeof(token));
    s_approval.code[0] = '\0';
}

// Asks whether someone approved the display.
static void poll_approval(void)
{
    static char url[300];
    char body[256];
    char error[40] = "";
    if (!is_current(ASK_ACCESS, s_approval.round)) {
        s_approval.code[0] = '\0';
        api_close(&s_api);
        return;
    }
    api_url(url, sizeof(url), "/api/v1/auth/device/token");
    snprintf(body, sizeof(body), "{\"grant_type\":\"" GRANT "\",\"device_code\":\"%s\"}", s_approval.code);
    if (!api_request(&s_api, url, NULL, body)) {
        return; // the code is still valid: try again
    }
    if (s_api.status == 200) {
        approved();
        api_close(&s_api);
        return;
    }
    parse_text(s_api.body, "error", error, sizeof(error));
    if (strcmp(error, "slow_down") == 0) {
        s_approval.interval_s += 5;
    } else if (strcmp(error, "expired_token") == 0) {
        ask_access(s_approval.round);
    } else if (strcmp(error, "access_denied") == 0) {
        s_approval.code[0] = '\0';
        state_lock();
        state.approval = is_current(ASK_ACCESS, s_approval.round) ? STEP_REFUSED : state.approval;
        state_show();
    }
}

static void run(void *arg)
{
    static request_t request;
    while (true) {
        bool waits = s_approval.code[0] != '\0';
        if (!xQueueReceive(s_requests, &request, waits ? pdMS_TO_TICKS(s_approval.interval_s * 1000) : portMAX_DELAY)) {
            poll_approval();
            continue;
        }
        if (!is_current(request.ask, request.round)) {
            continue;
        }
        switch (request.ask) {
        case ASK_SCAN:
            scan();
            break;
        case ASK_JOIN:
            join(&request);
            break;
        case ASK_SERVER:
            check_server(&request);
            break;
        case ASK_ACCESS:
            ask_access(request.round);
            break;
        }
    }
}

void setup_init(void)
{
    s_requests = xQueueCreate(8, sizeof(request_t));
    xTaskCreate(run, "setup", 10240, NULL, 4, NULL); // TLS runs on this task
}
