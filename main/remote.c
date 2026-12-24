#include "remote.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "log.h"
#include "plat.h"
#include "png.h"
#include "screen.h"
#include "settings.h"
#include "state.h"

#define VIEWERS_MAX 2
#define VIEWER_MS 5000 // the page asks for the picture several times per second
#define WRONG_MAX 5
#define REFUSED_MS 60000

static const char *TAG = "remote";

extern const char page_start[] asm("_binary_remote_html_start");

// The requests are served one at a time, by one task: no lock.
static httpd_handle_t s_server;
static struct {
    char id[24];
    int64_t seen_ms; // 0: free
} s_viewers[VIEWERS_MAX];
static int s_wrong;
static int64_t s_refused_until;
static BIG uint16_t s_pixels[SCREEN_PIXELS];

static esp_err_t answer(httpd_req_t *request, const char *status, const char *text)
{
    httpd_resp_set_status(request, status);
    httpd_resp_set_type(request, "text/plain");
    httpd_resp_sendstr(request, text);
    return ESP_OK;
}

static bool has_code(httpd_req_t *request)
{
    char given[8] = "";
    char code[sizeof(settings.remote_code)];
    int64_t now = plat_uptime_ms();
    if (now < s_refused_until) {
        answer(request, "429 Too Many Requests", "Too many wrong codes. Wait a minute.");
        return false;
    }
    state_lock();
    memcpy(code, settings.remote_code, sizeof(code));
    state_unlock();
    // A header, not a cookie: no other web site can have a browser send it.
    httpd_req_get_hdr_value_str(request, "X-Code", given, sizeof(given));
    if (code[0] != '\0' && strcmp(given, code) == 0) {
        s_wrong = 0;
        return true;
    }
    if (given[0] != '\0' && ++s_wrong >= WRONG_MAX) {
        s_wrong = 0;
        s_refused_until = now + REFUSED_MS;
        ESP_LOGW(TAG, "%d wrong codes: refusing everyone for a minute", WRONG_MAX);
    }
    answer(request, "401 Unauthorized", "Wrong code.");
    return false;
}

static bool is_viewer(httpd_req_t *request)
{
    char id[sizeof(s_viewers[0].id)] = "";
    if (!has_code(request)) {
        return false;
    }
    httpd_req_get_hdr_value_str(request, "X-Viewer", id, sizeof(id));
    int64_t now = plat_uptime_ms();
    int place = -1;
    for (int i = 0; i < VIEWERS_MAX; i++) {
        bool gone = s_viewers[i].seen_ms == 0 || now - s_viewers[i].seen_ms > VIEWER_MS;
        if (strcmp(s_viewers[i].id, id) == 0) {
            place = i;
            break;
        }
        place = gone && place < 0 ? i : place;
    }
    if (place < 0) {
        answer(request, "503 Service Unavailable", "Two people already look at this display.");
        return false;
    }
    strcpy(s_viewers[place].id, id);
    s_viewers[place].seen_ms = now;
    return true;
}

static int get_number(httpd_req_t *request, const char *name, int otherwise)
{
    char query[64];
    char value[16];
    if (httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK ||
        httpd_query_key_value(query, name, value, sizeof(value)) != ESP_OK) {
        return otherwise;
    }
    return (int)strtol(value, NULL, 10);
}

static esp_err_t send_page(httpd_req_t *request)
{
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    httpd_resp_set_hdr(request, "Content-Security-Policy",
                       "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; "
                       "frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
    return httpd_resp_sendstr(request, page_start);
}

static esp_err_t send_screen(httpd_req_t *request)
{
    char frame[12];
    if (!is_viewer(request)) {
        return ESP_OK;
    }
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    if (get_number(request, "after", -1) == (int)screen_frame()) {
        return answer(request, "204 No Content", "");
    }
    snprintf(frame, sizeof(frame), "%u", screen_copy(s_pixels));
    httpd_resp_set_hdr(request, "X-Frame", frame);
    httpd_resp_set_type(request, "application/octet-stream");
    return httpd_resp_send(request, (const char *)s_pixels, sizeof(s_pixels));
}

typedef struct {
    httpd_req_t *request;
    size_t length;
    char data[4096];
} pieces_t;

static void send_piece(void *user, const void *data, size_t size)
{
    pieces_t *pieces = user;
    while (size > 0) {
        size_t part = sizeof(pieces->data) - pieces->length;
        part = part < size ? part : size;
        memcpy(pieces->data + pieces->length, data, part);
        pieces->length += part;
        data = (const char *)data + part;
        size -= part;
        if (pieces->length == sizeof(pieces->data)) {
            httpd_resp_send_chunk(pieces->request, pieces->data, pieces->length);
            pieces->length = 0;
        }
    }
}

static esp_err_t send_png(httpd_req_t *request)
{
    static BIG pieces_t pieces;
    if (!has_code(request)) {
        return ESP_OK;
    }
    screen_copy(s_pixels);
    httpd_resp_set_type(request, "image/png");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    pieces.request = request;
    pieces.length = 0;
    png_encode(s_pixels, SCREEN_WIDTH, SCREEN_HEIGHT, send_piece, &pieces);
    if (pieces.length > 0) {
        httpd_resp_send_chunk(request, pieces.data, pieces.length);
    }
    return httpd_resp_send_chunk(request, NULL, 0);
}

static esp_err_t take_touch(httpd_req_t *request)
{
    if (!has_code(request)) {
        return ESP_OK;
    }
    int x = get_number(request, "x", -1);
    int y = get_number(request, "y", -1);
    if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) {
        return answer(request, "400 Bad Request", "x is 0 to 319, y is 0 to 239.");
    }
    screen_touch(x, y, get_number(request, "down", 0) != 0);
    return answer(request, "204 No Content", "");
}

static esp_err_t send_status(httpd_req_t *request)
{
    if (!has_code(request)) {
        return ESP_OK;
    }
    char *text = remote_status();
    httpd_resp_set_type(request, "application/json");
    esp_err_t err = httpd_resp_sendstr(request, text != NULL ? text : "{}");
    cJSON_free(text);
    return err;
}

static esp_err_t send_log(httpd_req_t *request)
{
    static BIG char text[LOG_SIZE + 1];
    if (!has_code(request)) {
        return ESP_OK;
    }
    httpd_resp_set_type(request, "text/plain; charset=utf-8");
    return httpd_resp_send(request, text, log_copy(text, sizeof(text)));
}

static void start(void)
{
    static const httpd_uri_t handlers[] = {
        {.uri = "/", .method = HTTP_GET, .handler = send_page},
        {.uri = "/screen", .method = HTTP_GET, .handler = send_screen},
        {.uri = "/screen.png", .method = HTTP_GET, .handler = send_png},
        {.uri = "/touch", .method = HTTP_POST, .handler = take_touch},
        {.uri = "/status", .method = HTTP_GET, .handler = send_status},
        {.uri = "/log", .method = HTTP_GET, .handler = send_log},
    };
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.lru_purge_enable = true; // browsers keep connections open
    if (httpd_start(&s_server, &config) != ESP_OK) {
        s_server = NULL;
        ESP_LOGE(TAG, "cannot start");
        return;
    }
    for (size_t i = 0; i < sizeof(handlers) / sizeof(handlers[0]); i++) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(s_server, &handlers[i]));
    }
    ESP_LOGI(TAG, "on");
}

static void stop(void)
{
    httpd_stop(s_server);
    s_server = NULL;
    memset(s_viewers, 0, sizeof(s_viewers));
    ESP_LOGI(TAG, "off");
}

void remote_tick(void)
{
    int viewers = 0;
    int64_t now = plat_uptime_ms();
    state_lock();
    bool wanted = state.remote_on && state.online;
    state_unlock();
    if (wanted && s_server == NULL) {
        start();
    } else if (!wanted && s_server != NULL) {
        stop();
    }
    for (int i = 0; i < VIEWERS_MAX; i++) {
        viewers += s_viewers[i].seen_ms != 0 && now - s_viewers[i].seen_ms <= VIEWER_MS;
    }
    state_lock();
    if (viewers != state.remote_viewers) {
        state.remote_viewers = viewers;
        state.version++;
    }
    state_unlock();
}

void plat_remote(bool on)
{
    if (on && !settings.remote_on) { // a code that was given to someone does not work for ever
        snprintf(settings.remote_code, sizeof(settings.remote_code), "%06" PRIu32, esp_random() % 1000000);
    }
    settings.remote_on = on;
    settings_save();
    strcpy(state.remote_code, settings.remote_code);
    state.remote_on = on;
    state.version++;
}

void remote_set(bool on)
{
    state_lock();
    plat_remote(on);
    state_unlock();
}

char *remote_status(void)
{
    static const char *const LINKS[] = {"down", "live", "polling"};
    cJSON *status = cJSON_CreateObject();
    cJSON_AddStringToObject(status, "version", plat_version());
    cJSON_AddNumberToObject(status, "uptimeS", plat_uptime_ms() / 1000);
    cJSON_AddNumberToObject(status, "time", plat_time());
    cJSON_AddNumberToObject(status, "resetReason", esp_reset_reason());
    cJSON_AddNumberToObject(status, "freeInternal", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(status, "lowestInternal", heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(status, "freeExternal", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    cJSON_AddNumberToObject(status, "frame", screen_frame());
    state_lock();
    cJSON_AddStringToObject(status, "network", state.ssid);
    cJSON_AddBoolToObject(status, "online", state.online);
    cJSON_AddNumberToObject(status, "rssi", state.rssi);
    cJSON_AddStringToObject(status, "address", state.address);
    cJSON_AddStringToObject(status, "server", state.server);
    cJSON_AddBoolToObject(status, "signedIn", state.signed_in);
    cJSON_AddBoolToObject(status, "accessLost", state.access_lost);
    cJSON_AddStringToObject(status, "approvalCode", state.approval == STEP_RUNNING ? state.approval_code : "");
    cJSON_AddStringToObject(status, "organization", state.org_name);
    cJSON_AddStringToObject(status, "link", LINKS[state.link]);
    cJSON_AddNumberToObject(status, "heardMsAgo", plat_uptime_ms() - state.heard_ms);
    cJSON_AddNumberToObject(status, "openIncidents", state.board.incidents_total);
    cJSON_AddNumberToObject(status, "failingChecks", state.board.checks[CHECK_DOWN] + state.board.checks[CHECK_DEGRADED]);
    cJSON_AddBoolToObject(status, "remote", state.remote_on);
    state_unlock();
    char *text = cJSON_PrintUnformatted(status);
    cJSON_Delete(status);
    return text;
}
