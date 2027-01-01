#include "link.h"

#include <stdio.h>
#include <string.h>

#include "api.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_transport.h"
#include "esp_transport_ssl.h"
#include "esp_transport_tcp.h"
#include "esp_transport_ws.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "parse.h"
#include "plat.h"
#include "report.h"
#include "settings.h"
#include "state.h"
#include "text.h"
#include "url.h"

// The protocol: https://docs.solidping.io/features/live-updates. The websocket only says what changed.

#define TIMEOUT_MS 10000
#define SILENCE_MS 40000        // the server sends a ping every 25 s
#define FETCH_PAUSE_MS 1000     // at most one refresh per second, whatever the server says
#define FETCH_ANYWAY_MS 3600000 // in case a message was lost
#define FETCH_ANYWAY_OLD_MS 300000 // the same with a server that also announces every run, and maybe not every change
#define POLL_MS 30000           // without a websocket
#define SOCKET_REFUSED_MS 600000 // how long to do without one when the server has live updates disabled
#define MESSAGE_SIZE 2048
#define TEXT(number) #number
#define TEXT_OF(number) TEXT(number)
#define LISTED TEXT_OF(LISTED_MAX)

#define CLOSE_NOT_A_MEMBER 4403
#define CLOSE_DISABLED 4404

static const char *TAG = "link";

static api_t s_api;
static settings_t s_settings; // those of the current connection
static char s_org[80];        // slug, known once the server answered
static char s_known_org[80];  // the same, for the other tasks: under the lock
static BIG board_t s_board;   // the last one received
static volatile unsigned s_epoch; // goes up on each sign-in or sign-out: older answers no longer count
static unsigned s_epoch_used;
static int64_t s_socket_refused_until;

static char s_check[UID_SIZE]; // the check whose page is open, under the lock
static volatile bool s_check_due;
static volatile bool s_check_moved; // another one than the websocket follows

typedef struct {
    esp_transport_handle_t network;
    esp_transport_handle_t socket;
    char message[MESSAGE_SIZE];
    size_t length;
    int frame_read;
    int close_code;
    bool incidents_due;
    bool checks_due;
    bool only_changes;        // the server leaves out the runs that change nothing
    char followed[UID_SIZE];  // the check whose runs it announces too
} live_t;

void link_reset(void)
{
    s_epoch++;
    s_known_org[0] = '\0';
    state.loaded = false;
    state.link = LINK_DOWN;
    memset(&state.board, 0, sizeof(state.board));
}

void link_org(char *out, size_t size)
{
    strlcpy(out, s_known_org, size);
}

static bool may_run(void)
{
    return state.online && state.signed_in && !state.access_lost && s_epoch == s_epoch_used;
}

static void heard(void)
{
    state_lock();
    state.heard_ms = plat_uptime_ms();
    state_unlock();
}

static void set_link(link_t link)
{
    if (state.link != link) {
        ESP_LOGI(TAG, "%s", link == LINK_LIVE ? "live" : link == LINK_POLLING ? "polling" : "not connected");
        state_lock();
        state.link = link;
        state_show();
    }
}

static void lose_access(void)
{
    ESP_LOGW(TAG, "the server refuses the access token");
    state_lock();
    if (s_epoch == s_epoch_used) {
        state.access_lost = true;
    }
    state_show();
}

// Fetches an address of the API. The answer is in s_api, whose status is 0 without one.
static bool get(const char *path)
{
    static char url[600];
    snprintf(url, sizeof(url), "%s/api/v1%s", s_settings.server, path);
    s_api.status = 0;
    if (!api_request(&s_api, url, s_settings.token, NULL)) {
        s_api.status = 0;
        return false;
    }
    heard();
    if (s_api.status == 401 || s_api.status == 403) {
        lose_access();
    } else if (s_api.status != 200) {
        ESP_LOGW(TAG, "%s: HTTP status %d", path, s_api.status);
    }
    return s_api.status == 200;
}

static bool get_org(const char *path)
{
    static char full[300];
    snprintf(full, sizeof(full), "/orgs/%s%s", s_org, path);
    return get(full);
}

static bool fetch_organization(void)
{
    char name[80];
    char clean[80];
    if (!get("/auth/me") || !parse_text(s_api.body, "organization.slug", s_org, sizeof(s_org))) {
        return false;
    }
    if (!parse_text(s_api.body, "organization.name", name, sizeof(name))) {
        strlcpy(name, s_org, sizeof(name));
    }
    text_clean(clean, sizeof(clean), name);
    state_lock();
    if (s_epoch == s_epoch_used) {
        strlcpy(s_known_org, s_org, sizeof(s_known_org));
    }
    if (s_epoch == s_epoch_used && strcmp(state.org_name, clean) != 0) {
        strlcpy(state.org_name, clean, sizeof(state.org_name));
        strlcpy(settings.org_name, clean, sizeof(settings.org_name));
        settings_save();
        state.version++;
    }
    state_unlock();
    return true;
}

// For the page About. On each connection: a server that was updated has restarted. Nothing else depends on it, so a
// proxy that refuses this address says nothing about the access token.
static void fetch_server_version(void)
{
    char url[300];
    char version[sizeof(state.server_version)];
    snprintf(url, sizeof(url), "%s/api/mgmt/version", s_settings.server);
    if (!api_request(&s_api, url, s_settings.token, NULL) || s_api.status != 200 ||
        !parse_text(s_api.body, "version", version, sizeof(version))) {
        ESP_LOGW(TAG, "the server does not give its version");
        return;
    }
    state_lock();
    if (s_epoch == s_epoch_used && strcmp(state.server_version, version) != 0) {
        strlcpy(state.server_version, version, sizeof(state.server_version));
        state.version++;
    }
    state_unlock();
}

static bool fetch_incidents(void)
{
    return get_org("/incidents?state=active&with=check&size=" LISTED) && parse_incidents(s_api.body, &s_board);
}

static bool fetch_total(const char *status, int *total)
{
    char path[64];
    snprintf(path, sizeof(path), "/checks?status=%s&limit=1", status);
    if (!get_org(path)) {
        return false;
    }
    int count = parse_total(s_api.body);
    *total = count >= 0 ? count : *total;
    return true;
}

static bool fetch_checks(void)
{
    if (!get_org("/checks?status=down,degraded&sort=attention&limit=" LISTED) || !parse_failing(s_api.body, &s_board)) {
        return false;
    }
    bool failing_cut = parse_total(s_api.body) > s_board.failing_count;
    if (!get_org("/checks?status=stale&limit=" LISTED) || !parse_silent(s_api.body, &s_board) ||
        !get_org("/checks?status=validating,warning&limit=" LISTED) || !parse_others(s_api.body, &s_board)) {
        return false;
    }
    bool others_cut = parse_total(s_api.body) > s_board.others_count;
    // Only a long list needs the exact numbers of each status.
    return (!failing_cut || (fetch_total("down", &s_board.checks[CHECK_DOWN]) &&
                             fetch_total("degraded", &s_board.checks[CHECK_DEGRADED]))) &&
           (!others_cut ||
            (fetch_total("validating", &s_board.checks[CHECK_VALIDATING]) &&
             fetch_total("warning", &s_board.checks[CHECK_WARNING]))) &&
           fetch_total("up", &s_board.checks[CHECK_UP]);
}

static void publish(void)
{
    state_lock();
    if (s_epoch == s_epoch_used && (!state.loaded || memcmp(&state.board, &s_board, sizeof(s_board)) != 0)) {
        state.board = s_board;
        state.loaded = true;
        state.version++;
    }
    state_unlock();
}

static bool fetch_board(void)
{
    if (!fetch_incidents() || !fetch_checks()) {
        return false;
    }
    publish();
    return true;
}

// The page of a check waits for its details.
static void serve_check(void)
{
    if (!s_check_due) {
        return;
    }
    s_check_due = false;
    char uid[UID_SIZE];
    char path[80];
    state_lock();
    strlcpy(uid, s_check, sizeof(uid));
    state_unlock();
    if (uid[0] == '\0') {
        return;
    }
    static BIG check_details_t details;
    memset(&details, 0, sizeof(details));
    details.state = DETAILS_FAILED;
    s_api.status = 0;
    snprintf(path, sizeof(path), "/checks/%s?with=last_result", uid);
    if (s_org[0] != '\0' && get_org(path)) {
        parse_check(s_api.body, &details);
    } else if (s_api.status == 404) {
        details.state = DETAILS_GONE;
    }
    state_lock();
    // What was read before is better than an error.
    if (strcmp(uid, s_check) == 0 && (details.state != DETAILS_FAILED || state.details.state == DETAILS_LOADING)) {
        state.details = details;
        state.version++;
    }
    state_unlock();
}

void plat_open_check(const char *uid)
{
    strlcpy(s_check, uid != NULL ? uid : "", sizeof(s_check));
    if (uid != NULL) {
        memset(&state.details, 0, sizeof(state.details));
        state.details.state = DETAILS_LOADING;
        s_check_due = true;
    }
    s_check_moved = true;
}

static bool send_frame(live_t *live, ws_transport_opcodes_t opcode, const char *data, int length)
{
    return esp_transport_ws_send_raw(live->socket, opcode | WS_TRANSPORT_OPCODES_FIN, data, length, TIMEOUT_MS) == length;
}

static bool send_text(live_t *live, const char *text)
{
    char copy[224]; // the transport masks the text in place, and a constant is in flash: writing there is a crash
    size_t length = strlcpy(copy, text, sizeof(copy));
    return length < sizeof(copy) && send_frame(live, WS_TRANSPORT_OPCODES_TEXT, copy, length);
}

// Without the kind `result_added`, a check that runs and changes nothing sends nothing.
static bool subscribe(live_t *live)
{
    return send_text(live, "{\"type\":\"subscribe\",\"entity\":\"incidents\"}") &&
           send_text(live, "{\"type\":\"subscribe\",\"entity\":\"checks\","
                           "\"kinds\":[\"created\",\"updated\",\"deleted\",\"status_changed\"]}");
}

// The page of a check shows its last run: the server announces all of them while the page is open. Without the kinds it
// would name them `results`, which a later server no longer sends.
static bool follow_check(live_t *live)
{
    if (!s_check_moved) {
        return true;
    }
    s_check_moved = false;
    char uid[UID_SIZE];
    char text[128 + UID_SIZE];
    state_lock();
    strlcpy(uid, s_check, sizeof(uid));
    state_unlock();
    if (strcmp(uid, live->followed) == 0) {
        return true;
    }
    if (live->followed[0] != '\0') {
        snprintf(text, sizeof(text), "{\"type\":\"unsubscribe\",\"entity\":\"check\",\"uid\":\"%s\"}", live->followed);
        if (!send_text(live, text)) {
            return false;
        }
    }
    strlcpy(live->followed, uid, sizeof(live->followed));
    if (uid[0] == '\0') {
        return true;
    }
    snprintf(text, sizeof(text),
             "{\"type\":\"subscribe\",\"entity\":\"check\",\"uid\":\"%s\","
             "\"kinds\":[\"updated\",\"deleted\",\"status_changed\",\"result_added\",\"incidents\"]}",
             uid);
    return send_text(live, text);
}

static bool open_socket(live_t *live)
{
    url_t url;
    if (!url_split(s_settings.server, &url)) {
        return false;
    }
    bool tls = strcmp(url.scheme, "https") == 0;
    live->network = tls ? esp_transport_ssl_init() : esp_transport_tcp_init();
    if (tls) {
        esp_transport_ssl_crt_bundle_attach(live->network, esp_crt_bundle_attach);
    }
    live->socket = esp_transport_ws_init(live->network);
    static char path[300];
    static char headers[256];
    snprintf(path, sizeof(path), "%s/api/v1/orgs/%s/events/ws", url.path, s_org);
    snprintf(headers, sizeof(headers), "Authorization: Bearer %s\r\n", s_settings.token);
    esp_transport_ws_config_t config = {
        .ws_path = path,
        .headers = headers,
        .user_agent = "solidping-display",
        .propagate_control_frames = true, // the code of a close frame says what to do next
    };
    if (esp_transport_ws_set_config(live->socket, &config) != ESP_OK ||
        esp_transport_connect(live->socket, url.host, url.port != 0 ? url.port : tls ? 443 : 80, TIMEOUT_MS) < 0) {
        ESP_LOGW(TAG, "no websocket, HTTP status %d", esp_transport_ws_get_upgrade_request_status(live->socket));
        return false;
    }
    return subscribe(live);
}

static void close_socket(live_t *live)
{
    if (live->socket != NULL) {
        esp_transport_close(live->socket);
        esp_transport_destroy(live->socket);
    }
    if (live->network != NULL) {
        esp_transport_destroy(live->network);
    }
}

// A result that changed nothing: servers before 0.82 send one for each run of a check, whatever the kinds asked for.
static bool is_only_results(const cJSON *message)
{
    const cJSON *kinds = cJSON_GetObjectItemCaseSensitive(message, "kinds");
    const char *kind = cJSON_GetStringValue(cJSON_GetArrayItem(kinds, 0));
    return cJSON_GetArraySize(kinds) == 1 && kind != NULL && strcmp(kind, "results") == 0;
}

static void handle(live_t *live)
{
    cJSON *message = cJSON_ParseWithLength(live->message, live->length);
    const char *type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(message, "type"));
    const char *entity = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(message, "entity"));
    if (type != NULL && strcmp(type, "hello") == 0) {
        set_link(LINK_LIVE);
    } else if (type != NULL && strcmp(type, "resync") == 0) {
        live->incidents_due = live->checks_due = s_check_due = true;
    } else if (type != NULL && strcmp(type, "subscribed") == 0) {
        live->only_changes |= cJSON_GetObjectItemCaseSensitive(message, "kinds") != NULL;
    } else if (type != NULL && entity != NULL && strcmp(type, "update") == 0) {
        s_check_due = s_check_due || strcmp(entity, "check") == 0;
        if (!is_only_results(message)) {
            live->incidents_due |= strcmp(entity, "incidents") == 0;
            live->checks_due |= strcmp(entity, "checks") == 0;
        }
    } else if (type != NULL && strcmp(type, "error") == 0) {
        ESP_LOGW(TAG, "the server refused a message: %.*s", (int)live->length, live->message);
    }
    cJSON_Delete(message);
}

// Reads what is there, a piece of a message or more. False when the connection is lost.
static bool receive(live_t *live)
{
    char buffer[512];
    int length = esp_transport_read(live->socket, buffer, sizeof(buffer), TIMEOUT_MS);
    if (length < 0) {
        return false;
    }
    switch (esp_transport_ws_get_read_opcode(live->socket)) {
    case WS_TRANSPORT_OPCODES_PING:
        return send_frame(live, WS_TRANSPORT_OPCODES_PONG, buffer, length);
    case WS_TRANSPORT_OPCODES_CLOSE:
        live->close_code = length >= 2 ? (uint8_t)buffer[0] << 8 | (uint8_t)buffer[1] : 0;
        ESP_LOGW(TAG, "closed by the server, code %d", live->close_code);
        return false;
    case WS_TRANSPORT_OPCODES_PONG:
        return true;
    default:
        break;
    }
    if (live->length + length <= sizeof(live->message)) { // a longer one is not for us
        memcpy(live->message + live->length, buffer, length);
    }
    live->length += length;
    live->frame_read += length;
    if (live->frame_read < esp_transport_ws_get_read_payload_len(live->socket)) {
        return true;
    }
    live->frame_read = 0;
    if (esp_transport_ws_get_fin_flag(live->socket)) {
        if (live->length > 0 && live->length <= sizeof(live->message)) {
            handle(live);
        }
        live->length = 0;
    }
    return true;
}

// Refreshes what the server said has changed.
static bool refresh(live_t *live)
{
    if (live->incidents_due) {
        live->incidents_due = false;
        if (!fetch_incidents()) {
            return false;
        }
    }
    if (live->checks_due) {
        live->checks_due = false;
        if (!fetch_checks()) {
            return false;
        }
    }
    publish();
    serve_check();
    return true;
}

// Stays connected, and returns when the connection is lost.
static void follow(live_t *live)
{
    int64_t last_heard = plat_uptime_ms();
    int64_t last_fetch = last_heard;
    int64_t last_full = last_heard;
    s_check_moved = true; // a new connection follows no check yet
    while (may_run()) {
        int64_t now = plat_uptime_ms();
        if (now - last_heard >= SILENCE_MS) {
            ESP_LOGW(TAG, "the server does not answer any more");
            return;
        }
        if (now - last_full >= (live->only_changes ? FETCH_ANYWAY_MS : FETCH_ANYWAY_OLD_MS)) {
            last_full = now;
            live->incidents_due = live->checks_due = true;
        }
        if (!follow_check(live)) {
            return;
        }
        bool waits = state.details.state == DETAILS_LOADING && s_check_due;
        if (waits || ((live->incidents_due || live->checks_due || s_check_due) && now - last_fetch >= FETCH_PAUSE_MS)) {
            last_fetch = now;
            if (!refresh(live)) {
                return;
            }
        }
        int ready = esp_transport_poll_read(live->socket, 100);
        if (ready < 0 || (ready > 0 && !receive(live))) {
            return;
        }
        if (ready > 0) {
            last_heard = plat_uptime_ms();
            heard();
        }
    }
}

// Connects and stays connected. Returns whether the server answered.
static bool run_once(void)
{
    static BIG live_t live;
    memset(&live, 0, sizeof(live));
    if (!fetch_organization()) {
        return false;
    }
    bool wanted = plat_uptime_ms() >= s_socket_refused_until;
    bool open = wanted && open_socket(&live);
    bool fetched = fetch_board(); // after the subscription: nothing is missed in between
    if (fetched) {
        fetch_server_version();
        report_server_back();
    }
    if (fetched && open) {
        follow(&live);
        set_link(LINK_DOWN);
    } else if (fetched && !wanted) {
        set_link(LINK_POLLING);
    }
    close_socket(&live);
    if (live.close_code == CLOSE_DISABLED) {
        s_socket_refused_until = plat_uptime_ms() + SOCKET_REFUSED_MS;
        set_link(LINK_POLLING);
    } else if (live.close_code == CLOSE_NOT_A_MEMBER) {
        lose_access();
    }
    return fetched;
}

static void run(void *arg)
{
    static const int delays_ms[] = {1000, 2000, 5000, 10000, 30000};
    size_t failures = 0;
    while (true) {
        if (!may_run()) {
            set_link(LINK_DOWN);
            api_close(&s_api);
            state_lock();
            if (s_epoch != s_epoch_used) {
                s_epoch_used = s_epoch;
                s_org[0] = '\0';
                s_socket_refused_until = 0;
            }
            s_settings = settings;
            state_unlock();
            failures = 0;
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        int64_t start = plat_uptime_ms();
        bool answered = run_once();
        // A connection that lasted was fine, and the next one is tried soon.
        failures = answered && plat_uptime_ms() - start >= 60000 ? 0 : failures;
        int delay_ms = state.link == LINK_POLLING ? POLL_MS : delays_ms[failures];
        failures += failures < sizeof(delays_ms) / sizeof(delays_ms[0]) - 1;
        for (int64_t end = plat_uptime_ms() + delay_ms; may_run() && plat_uptime_ms() < end;) {
            serve_check();
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
}

void link_init(void)
{
    xTaskCreate(run, "link", 10240, NULL, 4, NULL); // TLS runs on this task
}
