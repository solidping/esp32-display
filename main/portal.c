#include "portal.h"

#include <ctype.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"
#include "dns.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lang.h"
#include "lwip/sockets.h"
#include "plat.h"
#include "screen.h"
#include "sdkconfig.h"
#include "settings.h"
#include "state.h"
#include "ui.h"
#include "wifi.h"

#define BODY_MAX 1400 // every byte of the longest values, percent-encoded
#define TICK_MS 100
#define IDLE_MS (10 * 60 * 1000)
#define CLOSE_MS 4000 // the page reads that it worked before the hotspot closes
#define ANSWER_MS 500 // joining moves the hotspot to the channel of the network, and phones lose it for a moment

static const char *TAG = "portal";

extern const char page[] asm("_binary_portal_html_start");

typedef enum { PHASE_IDLE, PHASE_JOINING, PHASE_SERVER, PHASE_DONE, PHASE_ERROR } phase_t;

// What the page asked for.
typedef struct {
    char ssid[33];
    char password[65];
    char server[201];
    prefs_t prefs;
    int update_every_h;
    bool alpha;
    bool health;
} request_t;

static atomic_bool s_open;
static httpd_handle_t s_server;
// Under the lock of the state.
static phase_t s_phase;
static const char *s_error;
static request_t s_request;
static bool s_asked;
static int64_t s_used_ms;
static int64_t s_close_ms; // 0: not yet

// The server listens on every interface: refuse what comes from the network the display joins.
static bool from_hotspot(httpd_req_t *req)
{
#ifdef CONFIG_DISPLAY_QEMU
    return true;
#else
    struct sockaddr_storage local;
    socklen_t length = sizeof(local);
    if (getsockname(httpd_req_to_sockfd(req), (struct sockaddr *)&local, &length) != 0) {
        return false;
    }
    uint32_t ip = 0;
    if (local.ss_family == AF_INET) {
        ip = ((struct sockaddr_in *)&local)->sin_addr.s_addr;
    } else if (local.ss_family == AF_INET6) { // IPv4 client on the server's IPv6 socket
        ip = ((struct sockaddr_in6 *)&local)->sin6_addr.un.u32_addr[3];
    }
    return ip == HOTSPOT_IP;
#endif
}

// The page adds this header. A web page of another origin cannot, without an agreement that this server never gives.
static bool from_page(httpd_req_t *req)
{
    return httpd_req_get_hdr_value_len(req, "X-Setup") > 0;
}

static esp_err_t refuse(httpd_req_t *req)
{
    return httpd_resp_send_err(req, HTTPD_403_FORBIDDEN, "Forbidden");
}

static void used(void)
{
    state_lock();
    s_used_ms = plat_uptime_ms();
    state_unlock();
}

static esp_err_t send_json(httpd_req_t *req, cJSON *json)
{
    char *text = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);
    if (text == NULL) {
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_sendstr(req, text);
    cJSON_free(text);
    return err;
}

static esp_err_t get_page(httpd_req_t *req)
{
    if (!from_hotspot(req)) {
        return refuse(req);
    }
    used();
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, page);
}

static esp_err_t get_status(httpd_req_t *req)
{
    static const char *const PHASES[] = {"idle", "joining", "checkingServer", "done", "error"};
    if (!from_hotspot(req)) {
        return refuse(req);
    }
    cJSON *json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "name", plat_name());
    cJSON_AddStringToObject(json, "version", plat_version());
    cJSON *languages = cJSON_AddArrayToObject(json, "languages");
    for (int i = 0; i < LANGUAGES; i++) {
        cJSON_AddItemToArray(languages, cJSON_CreateString(lang_name(i)));
    }
    state_lock();
    bool tried = s_phase != PHASE_IDLE;
    const prefs_t *prefs = ui_get_prefs();
    cJSON_AddStringToObject(json, "phase", PHASES[s_phase]);
    cJSON_AddStringToObject(json, "error", s_error != NULL ? s_error : "");
    cJSON_AddStringToObject(json, "ssid", tried ? s_request.ssid : settings.ssid);
    cJSON_AddStringToObject(json, "serverUrl", tried ? s_request.server : settings.server);
    cJSON_AddStringToObject(json, "savedSsid", settings.ssid);
    cJSON_AddStringToObject(json, "savedServerUrl", settings.server);
    cJSON_AddBoolToObject(json, "signedIn", state.signed_in);
    cJSON_AddNumberToObject(json, "language", prefs->language);
    cJSON_AddNumberToObject(json, "brightness", prefs->brightness);
    cJSON_AddNumberToObject(json, "brightnessIncident", prefs->brightness_incident);
    cJSON_AddBoolToObject(json, "flipped", prefs->flipped);
    cJSON_AddNumberToObject(json, "updateHours", state.update.every_h);
    cJSON_AddBoolToObject(json, "alpha", state.update.alpha);
    cJSON_AddBoolToObject(json, "reports", state.update.health);
    if (s_phase == PHASE_DONE && s_close_ms == 0) {
        s_close_ms = plat_uptime_ms() + CLOSE_MS;
    }
    state_unlock();
    return send_json(req, json);
}

static esp_err_t send_networks(httpd_req_t *req)
{
    cJSON *json = cJSON_CreateObject();
    cJSON *data = cJSON_AddArrayToObject(json, "data");
    state_lock();
    for (int i = 0; i < state.networks_count; i++) {
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "ssid", state.networks[i].ssid);
        cJSON_AddNumberToObject(item, "rssi", state.networks[i].rssi);
        cJSON_AddBoolToObject(item, "secured", state.networks[i].secured);
        cJSON_AddBoolToObject(item, "supported", state.networks[i].supported);
        cJSON_AddItemToArray(data, item);
    }
    state_unlock();
    return send_json(req, json);
}

static esp_err_t get_networks(httpd_req_t *req)
{
    return from_hotspot(req) ? send_networks(req) : refuse(req);
}

// Waits for the task of the setup to do what was asked. Returns how it ended.
static step_t wait_for(const volatile step_t *step)
{
    while (*step == STEP_RUNNING) {
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }
    return *step;
}

static bool is_busy(void)
{
    return s_asked || s_phase == PHASE_JOINING || s_phase == PHASE_SERVER;
}

static esp_err_t post_scan(httpd_req_t *req)
{
    if (!from_hotspot(req) || !from_page(req)) {
        return refuse(req);
    }
    used();
    state_lock();
    bool busy = is_busy();
    if (!busy) {
        plat_scan();
    }
    state_unlock();
    if (!busy) {
        wait_for(&state.scan);
    }
    return send_networks(req);
}

static int hex(char c)
{
    return isdigit((unsigned char)c) ? c - '0' : (tolower((unsigned char)c) - 'a') + 10;
}

// Reads a field of a form-encoded body. False when it is absent, too long or malformed.
static bool form_value(const char *body, const char *name, char *out, size_t size)
{
    size_t name_length = strlen(name);
    const char *p = body;
    while (strncmp(p, name, name_length) != 0 || p[name_length] != '=') {
        p = strchr(p, '&');
        if (p == NULL) {
            return false;
        }
        p++;
    }
    size_t length = 0;
    for (p += name_length + 1; *p != '\0' && *p != '&'; p++) {
        char c = *p;
        if (c == '+') {
            c = ' ';
        } else if (c == '%') {
            if (!isxdigit((unsigned char)p[1]) || !isxdigit((unsigned char)p[2])) {
                return false;
            }
            c = (char)(hex(p[1]) << 4 | hex(p[2]));
            p += 2;
        }
        if (c == '\0' || length + 1 >= size) {
            return false;
        }
        out[length++] = c;
    }
    out[length] = '\0';
    return true;
}

// A number of the body between two bounds, `saved` without a valid one.
static int form_number(const char *body, const char *name, int least, int most, int saved)
{
    char value[8];
    char *end;
    if (!form_value(body, name, value, sizeof(value)) || value[0] == '\0') {
        return saved;
    }
    long number = strtol(value, &end, 10);
    return *end == '\0' && number >= least && number <= most ? (int)number : saved;
}

static bool normalize_url(char *url)
{
    size_t scheme = strncasecmp(url, "https://", 8) == 0 ? 8 : strncasecmp(url, "http://", 7) == 0 ? 7 : 0;
    size_t length = strlen(url);
    while (length > scheme && url[length - 1] == '/') {
        url[--length] = '\0';
    }
    if (scheme == 0 || length == scheme) {
        return false;
    }
    for (size_t i = 0; i < length; i++) {
        if ((unsigned char)url[i] <= ' ' || (unsigned char)url[i] >= 0x7f || strchr("?#\"<>\\", url[i])) {
            return false;
        }
    }
    return true;
}

// Under the lock. Returns NULL, or the code of what is wrong.
static const char *read_request(const char *body, request_t *out)
{
    static const int HOURS[] = {0, 1, 6, 12, 24, 48, 96};
    if (!form_value(body, "ssid", out->ssid, sizeof(out->ssid)) || out->ssid[0] == '\0') {
        return "invalidSsid";
    }
    if (!form_value(body, "password", out->password, sizeof(out->password)) ||
        (out->password[0] != '\0' && strlen(out->password) < 8)) {
        return "invalidPassword";
    }
    if (!form_value(body, "serverUrl", out->server, sizeof(out->server)) || !normalize_url(out->server)) {
        return "invalidServerUrl";
    }
    // Only for the same server: whoever is in range of the open hotspot cannot use the saved password to move the
    // display to theirs.
    if (form_number(body, "keepPassword", 0, 1, 0) == 1) {
        if (strcmp(out->ssid, settings.ssid) != 0 || strcmp(out->server, settings.server) != 0) {
            return "invalidPassword";
        }
        memcpy(out->password, settings.password, sizeof(out->password));
    }
    out->prefs = *ui_get_prefs();
    out->prefs.language = form_number(body, "language", 0, LANGUAGES - 1, out->prefs.language);
    out->prefs.brightness = form_number(body, "brightness", 5, 100, out->prefs.brightness);
    out->prefs.brightness_incident = form_number(body, "brightnessIncident", 5, 100, out->prefs.brightness_incident);
    out->prefs.flipped = form_number(body, "flipped", 0, 1, out->prefs.flipped);
    out->update_every_h = state.update.every_h;
    int hours = form_number(body, "updateHours", 0, 96, out->update_every_h);
    for (size_t i = 0; i < sizeof(HOURS) / sizeof(HOURS[0]); i++) {
        out->update_every_h = hours == HOURS[i] ? hours : out->update_every_h;
    }
    out->alpha = form_number(body, "alpha", 0, 1, state.update.alpha);
    out->health = form_number(body, "reports", 0, 1, state.update.health);
    return NULL;
}

static esp_err_t post_setup(httpd_req_t *req)
{
    if (!from_hotspot(req) || !from_page(req)) {
        return refuse(req);
    }
    used();
    char *body = req->content_len <= BODY_MAX ? malloc(req->content_len + 1) : NULL;
    if (body == NULL) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "tooLong");
    }
    size_t length = 0;
    while (length < req->content_len) {
        int read = httpd_req_recv(req, body + length, req->content_len - length);
        if (read <= 0) {
            explicit_bzero(body, length);
            free(body);
            return ESP_FAIL;
        }
        length += read;
    }
    body[length] = '\0';

    static request_t request;
    memset(&request, 0, sizeof(request));
    state_lock();
    bool busy = is_busy();
    const char *error = busy ? NULL : read_request(body, &request);
    if (!busy && error == NULL) {
        s_request = request;
        s_asked = true;
        s_phase = PHASE_JOINING;
        s_error = NULL;
        s_close_ms = 0;
    }
    state_unlock();
    explicit_bzero(body, length);
    explicit_bzero(&request, sizeof(request));
    free(body);
    if (error != NULL) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, error);
    }
    httpd_resp_set_status(req, busy ? "409 Conflict" : "202 Accepted");
    return httpd_resp_sendstr(req, busy ? "busy" : "");
}

// Any other address: phones probe one of their own to find a captive page, this sends them to ours.
static esp_err_t redirect(httpd_req_t *req, httpd_err_code_t error)
{
    if (!from_hotspot(req)) {
        return refuse(req);
    }
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://" HOTSPOT_IP_TEXT "/");
    return httpd_resp_sendstr(req, "SolidPing setup"); // iOS shows its sheet only for an answer with a body
}

static bool start_server(void)
{
    static const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = get_page},
        {.uri = "/api/networks", .method = HTTP_GET, .handler = get_networks},
        {.uri = "/api/networks/scan", .method = HTTP_POST, .handler = post_scan},
        {.uri = "/api/status", .method = HTTP_GET, .handler = get_status},
        {.uri = "/api/setup", .method = HTTP_POST, .handler = post_setup},
    };
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 6144;
    config.lru_purge_enable = true; // phones open many connections and keep them
    if (httpd_start(&s_server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "no memory for the setup page");
        return false;
    }
    for (size_t i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(s_server, &routes[i]));
    }
    ESP_ERROR_CHECK(httpd_register_err_handler(s_server, HTTPD_404_NOT_FOUND, redirect));
    return true;
}

static void set_phase(phase_t phase, const char *error)
{
    state_lock();
    s_phase = phase;
    s_error = error;
    s_used_ms = plat_uptime_ms();
    state_show();
}

// What was asked, one step after the other.
static void apply(void)
{
    vTaskDelay(pdMS_TO_TICKS(ANSWER_MS));
    state_lock();
    s_asked = false;
    prefs_t prefs = s_request.prefs;
    plat_set_update_frequency(s_request.update_every_h);
    plat_set_test_versions(s_request.alpha, s_request.health);
    plat_save_prefs(&prefs);
    // The access is for one server. When it was refused, the display asks for another one.
    if (state.access_lost || strcmp(s_request.server, settings.server) != 0) {
        plat_sign_out();
    }
    plat_join(s_request.ssid, s_request.password);
    state_show();
    screen_set_prefs(&prefs);

    step_t step = wait_for(&state.join);
    if (step != STEP_DONE) {
        set_phase(PHASE_ERROR, step == STEP_REFUSED ? "wrongPassword" : "joinFailed");
        return;
    }
    set_phase(PHASE_SERVER, NULL);
    state_lock();
    plat_check_server(s_request.server);
    state_unlock();
    step = wait_for(&state.server_check);
    if (step != STEP_DONE) {
        set_phase(PHASE_ERROR, step == STEP_REFUSED ? "notSolidPing" : "serverUnreachable");
        return;
    }
    ESP_LOGI(TAG, "done");
    set_phase(PHASE_DONE, NULL);
}

static bool is_over(void)
{
    int64_t now = plat_uptime_ms();
    state_lock();
    bool finished = s_phase == PHASE_DONE && s_close_ms != 0 && now >= s_close_ms;
    bool unused = now - s_used_ms >= (s_phase == PHASE_DONE ? 6 * CLOSE_MS : IDLE_MS); // the phone may be gone
    bool over = finished || (unused && settings.ssid[0] != '\0');
    state_unlock();
    return over;
}

static void run(void *arg)
{
    state_lock();
    s_phase = PHASE_IDLE;
    s_error = NULL;
    s_asked = false;
    s_close_ms = 0;
    s_used_ms = plat_uptime_ms();
    state.hotspot = true;
    state.hotspot_name[0] = '\0';
    state.join = STEP_IDLE;
    state.server_check = STEP_IDLE;
    plat_scan(); // before the hotspot opens: a scan leaves its channel
    state_show();
    wait_for(&state.scan);

    uint8_t mac[6];
    char name[sizeof(state.hotspot_name)];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_EFUSE_FACTORY));
    snprintf(name, sizeof(name), "SolidPing-%02X%02X", mac[4], mac[5]);
    wifi_hotspot_start(name);
    dns_start();
    bool open = start_server();
    if (open) {
        state_lock();
        strcpy(state.hotspot_name, name);
        state_show();
        ESP_LOGI(TAG, "open: %s, http://" HOTSPOT_IP_TEXT, name);
    }
    while (open && !is_over()) {
        if (s_asked) {
            apply();
        }
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }

    if (open) {
        httpd_stop(s_server);
    }
    dns_stop();
    wifi_hotspot_stop();
    static settings_t known;
    state_lock();
    known = settings;
    bool offline = !wifi_is_online(&state.rssi, state.address);
    explicit_bzero(&s_request, sizeof(s_request));
    state.hotspot = false;
    state_show();
    if (offline && known.ssid[0] != '\0') { // nothing tried to join it while the hotspot was open
        wifi_join_forever(known.ssid, known.password);
    }
    explicit_bzero(&known, sizeof(known));
    ESP_LOGI(TAG, "closed");
    s_open = false;
    vTaskDelete(NULL);
}

void plat_open_setup(void)
{
    portal_open();
}

void portal_open(void)
{
    if (!atomic_exchange(&s_open, true)) {
        xTaskCreate(run, "portal", 4096, NULL, 4, NULL);
    }
}
