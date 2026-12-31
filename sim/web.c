// The interface in a web page: the code of the display, compiled to WebAssembly, on made-up data that the page
// can change.
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "fake.h"
#include "lvgl.h"
#include "plat.h"
#include "ui.h"

#define EXPORT(name) __attribute__((export_name(#name)))
#define IMPORT(name) __attribute__((import_module("env"), import_name(#name)))

IMPORT(js_backlight) void js_backlight(int percent, int ramp_ms);
IMPORT(js_led) void js_led(int rgb);
IMPORT(js_play) void js_play(int sound, int volume);

static uint16_t s_screen[240][320];
static double s_ms;
static lv_point_t s_finger;
static bool s_pressed;
static int s_number = 42;
static bool s_offline;

// What the network would answer, a moment later.
typedef enum { NOTHING, SCANNED, JOINED, SERVER_FOUND, CODE, APPROVED, LOADED, CHECK_LOADED, UPDATE_FOUND, UPDATE_RECEIVED } answer_t;
static answer_t s_answer;
static double s_answer_ms;
static char s_wanted[33];

static void answer_in(int ms, answer_t answer)
{
    s_answer = answer;
    s_answer_ms = s_ms + ms;
}

int64_t plat_uptime_ms(void) { return (int64_t)s_ms; }
int64_t plat_time(void) { return time(NULL); }
void plat_backlight(int percent, int ramp_ms) { js_backlight(percent, ramp_ms); }
void plat_led(uint32_t rgb) { js_led((int)rgb); }
void plat_play(sound_t sound, int volume) { js_play(sound, volume); }
void plat_save_prefs(const prefs_t *prefs) {}

void plat_scan(void)
{
    fake_store.scan = STEP_RUNNING;
    answer_in(1500, SCANNED);
}

void plat_join(const char *ssid, const char *password)
{
    snprintf(s_wanted, sizeof(s_wanted), "%s", ssid);
    fake_store.join = STEP_RUNNING;
    answer_in(1500, JOINED);
}

void plat_join_cancel(void) { s_answer = NOTHING; }

void plat_check_server(const char *url)
{
    fake_store.server_check = STEP_RUNNING;
    snprintf(fake_store.server, sizeof(fake_store.server), "%s", url);
    answer_in(800, SERVER_FOUND);
}

void plat_ask_access(void)
{
    fake_store.approval = STEP_RUNNING;
    fake_store.approval_code[0] = '\0';
    answer_in(500, CODE);
}

void plat_ask_access_cancel(void) { s_answer = s_answer == CODE || s_answer == APPROVED ? NOTHING : s_answer; }
void plat_update(void)
{
    fake_store.update.step = STEP_RUNNING;
    answer_in(1000, UPDATE_FOUND);
}

void plat_set_update_frequency(int every_h) { fake_store.update.every_h = every_h; }
void plat_set_test_versions(bool alpha, bool health)
{
    fake_store.update.alpha = alpha;
    fake_store.update.health = health;
}
void plat_sign_out(void) { fake_store.signed_in = fake_store.loaded = false; }

void plat_report(report_reason_t reason)
{
    fake_store.report = STEP_DONE;
    fake_store.version++;
}

void plat_open_check(const char *uid)
{
    if (uid != NULL) {
        fake_store.details.state = DETAILS_LOADING;
        answer_in(400, CHECK_LOADED);
    }
}

static void calm(void)
{
    fake_store.board = (board_t){0};
    add_others();
    fake_store.board.silent_count = 0; // the page would not be green
    fake_store.board.checks[CHECK_NO_DATA] = 0;
    fake_store.board.checks[CHECK_UP] = 124;
}

static void answer(void)
{
    answer_t what = s_answer;
    s_answer = NOTHING;
    switch (what) {
    case SCANNED:
        fake_networks();
        break;
    case JOINED:
        fake_store.join = STEP_DONE;
        fake_store.online = true;
        fake_store.rssi = -52;
        strcpy(fake_store.address, "192.168.1.42");
        strcpy(fake_store.ssid, s_wanted);
        break;
    case SERVER_FOUND:
        fake_store.server_check = STEP_DONE;
        break;
    case CODE:
        fake_approval();
        answer_in(6000, APPROVED);
        break;
    case APPROVED:
        fake_store.approval = STEP_DONE;
        fake_store.signed_in = true;
        strcpy(fake_store.org_name, "acme");
        answer_in(900, LOADED);
        break;
    case LOADED:
        fake_store.loaded = true;
        fake_store.link = LINK_LIVE;
        fake_store.heard_ms = plat_uptime_ms();
        calm();
        break;
    case CHECK_LOADED: {
        // The page asks for the first check: good enough here, the details are the same for all.
        open_check_details();
        break;
    }
    case UPDATE_FOUND:
        fake_store.update.installing = true;
        fake_store.update.percent = 0;
        strcpy(fake_store.update.version, "1.1.0");
        answer_in(200, UPDATE_RECEIVED);
        break;
    case UPDATE_RECEIVED:
        if (++fake_store.update.percent <= 100) {
            answer_in(100, UPDATE_RECEIVED);
        } else { // the restart
            fake_store.update.installing = false;
            fake_store.update.step = STEP_DONE;
            ui_restart();
        }
        break;
    case NOTHING:
        return;
    }
    fake_store.version++;
}

static uint32_t get_tick(void) { return (uint32_t)s_ms; }
static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) { lv_display_flush_ready(display); }

static void read_finger(lv_indev_t *indev, lv_indev_data_t *data)
{
    data->point = s_finger;
    data->state = s_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

EXPORT(start) uint16_t *start(void)
{
    static const prefs_t prefs = PREFS_DEFAULT;
    s_ms = 60000;
    lv_init();
    lv_tick_set_cb(get_tick);
    lv_display_t *display = lv_display_create(320, 240);
    lv_display_set_buffers(display, s_screen, NULL, sizeof(s_screen), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    lv_indev_t *finger = lv_indev_create();
    lv_indev_set_type(finger, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(finger, read_finger);
    fake_connected();
    calm();
    ui_init(&prefs);
    s_ms += 20000; // the start counts as a touch, and a recent touch turns an alert into a banner
    return &s_screen[0][0];
}

EXPORT(tick) void tick(double ms)
{
    s_ms += ms;
    if (!s_offline) {
        fake_store.heard_ms = plat_uptime_ms();
    }
    if (s_answer != NOTHING && s_ms >= s_answer_ms) {
        answer();
    }
    lv_timer_handler();
}

EXPORT(touch) void touch(int x, int y, int pressed)
{
    s_finger = (lv_point_t){x, y};
    s_pressed = pressed;
}

static void open_incident(void)
{
    static const struct {
        incident_kind_t kind;
        const char *name;
        const char *region;
        const char *type;
        const char *reason;
    } list[] = {
        {KIND_DOWN, "Paris - Base de données", "Paris", "tcp", "connect tcp 10.0.4.12:5432: connection refused after 3 attempts"},
        {KIND_DEGRADED, "Checkout API", "Kansas City", "http", "response time 2.4 s, above 1 s"},
        {KIND_DOWN, "api.acme.com /health", "Paris", "http", "expected status 200, got 503 Service Unavailable"},
        {KIND_SLO_BURN, "api.acme.com /search", "", "http", "the error budget of the month will be spent in 2 days"},
        {KIND_CRITICAL, "Payments are refused for some customers", "", "", "Declared from Slack. We are looking into it with the provider."},
    };
    static int next;
    board_t *board = &fake_store.board;
    if (board->incidents_count == LISTED_MAX || board->failing_count == LISTED_MAX) {
        return;
    }
    int i = next++ % 5;
    memmove(&board->incidents[1], &board->incidents[0], board->incidents_count * sizeof(incident_t));
    incident_t *incident = &board->incidents[0];
    *incident = (incident_t){.number = ++s_number, .kind = list[i].kind, .started = plat_time(), .failures = 3};
    snprintf(incident->uid, UID_SIZE, "i%d", s_number);
    snprintf(incident->name, NAME_SIZE, "%s", list[i].name);
    snprintf(incident->region, sizeof(incident->region), "%s", list[i].region);
    snprintf(incident->reason, sizeof(incident->reason), "%s", list[i].reason);
    board->incidents_total = ++board->incidents_count;
    if (list[i].type[0] != '\0') {
        add_check(list[i].kind == KIND_DOWN ? CHECK_DOWN : CHECK_DEGRADED, list[i].name, list[i].type, 0);
        board->checks[CHECK_UP]--;
    }
}

EXPORT(act) void act(int action)
{
    board_t *board = &fake_store.board;
    switch (action) {
    case 0:
        open_incident();
        break;
    case 1:
        for (int i = 0; i < 5; i++) {
            open_incident();
        }
        break;
    case 2:
        for (int i = 0; i < board->incidents_count; i++) {
            board->incidents[i].acknowledged = plat_time();
        }
        break;
    case 3:
        calm();
        break;
    case 4: // the data becomes two minutes old at once
        s_offline = !s_offline;
        fake_store.online = !s_offline;
        fake_store.link = s_offline ? LINK_DOWN : LINK_LIVE;
        fake_store.heard_ms = plat_uptime_ms() - (s_offline ? 120000 : 0);
        break;
    case 5:
        fake_new_device();
        fake_store.access_lost = false;
        fake_store.version++;
        ui_restart();
        break;
    }
    fake_store.version++;
}
