// Draws the interface on a computer, without the display: `sim <directory>` writes one PNG for each screen, in English,
// then the same in one directory for each other language. A text that is cut or covers another one only in that language
// is an error. Then it checks that quick taps are not lost, the choice of the language, and the two fingers that report a
// problem.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "fake.h"
#include "lvgl.h"
#include "src/misc/lv_area_private.h"
#include "src/widgets/label/lv_label_private.h"
#include "pages.h"
#include "plat.h"
#include "png.h"
#include "ui.h"

#define NOW 1000000000
#define MIN 60
#define HOUR 3600

static prefs_t s_prefs = PREFS_DEFAULT;
static uint32_t s_ms = 60000;
static uint16_t s_screen[240][320];
static lv_point_t s_finger;
static bool s_pressed;
static bool s_scan_takes_time;
static int s_fingers = 1; // down when s_pressed
static int s_reports;
static int s_backlight;
static uint32_t s_light;
static int s_sounds; // of a lost connection
static report_reason_t s_reason;

// Platform

int64_t plat_uptime_ms(void) { return s_ms; }
int64_t plat_time(void) { return NOW; }
void plat_backlight(int percent, int ramp_ms) { s_backlight = percent; }
void plat_led(uint32_t rgb) { s_light = rgb; }
void plat_play(sound_t sound, int volume) { s_sounds += sound == SOUND_LOST; }
void plat_save_prefs(const prefs_t *prefs) {}
void plat_scan(void) { fake_store.scan = s_scan_takes_time ? STEP_RUNNING : fake_store.scan; }
void plat_join(const char *ssid, const char *password) {}
void plat_join_cancel(void) {}
void plat_check_server(const char *url) { fake_store.server_check = STEP_DONE; }
void plat_ask_access(void) {}
void plat_ask_access_cancel(void) {}
void plat_sign_out(void) {}
void plat_update(void) { fake_store.update.step = STEP_RUNNING; }
void plat_set_update_frequency(int every_h) { fake_store.update.every_h = every_h; }
void plat_set_test_versions(bool alpha, bool health)
{
    fake_store.update.alpha = alpha;
    fake_store.update.health = health;
}
void plat_open_check(const char *uid) {}

void plat_report(report_reason_t reason)
{
    s_reports++;
    s_reason = reason;
    fake_store.report = STEP_RUNNING;
    fake_store.version++;
}

static uint32_t get_tick(void) { return s_ms; }

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) { lv_display_flush_ready(display); }

static void read_finger(lv_indev_t *indev, lv_indev_data_t *data)
{
    data->point = s_finger;
    bool pressed = ui_finger(indev, s_pressed ? s_fingers : 0, &s_screen[0][0]);
    data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void run(int ms)
{
    for (int i = 0; i < ms; i += 10) {
        s_ms += 10;
        lv_timer_handler();
    }
}

static void tap(int x, int y)
{
    s_finger = (lv_point_t){x, y};
    s_pressed = true;
    run(80);
    s_pressed = false;
    run(160);
}

static void drag(int x, int from, int to)
{
    s_finger = (lv_point_t){x, from};
    s_pressed = true;
    run(60);
    for (int i = 1; i <= 20; i++) {
        s_finger.y = from + (to - from) * i / 20;
        run(20);
    }
    run(200);
    s_pressed = false;
    run(1000);
}

static void changed(void)
{
    fake_store.version++;
    run(700);
}

// One finger, then a second one for `ms`, then one alone for a reading, as the real panel does.
static void two_fingers(int x, int y, int ms)
{
    s_finger = (lv_point_t){x, y};
    s_pressed = true;
    s_fingers = 1;
    run(100);
    s_fingers = 2;
    run(ms);
    s_fingers = 1;
    run(30);
    s_pressed = false;
    run(200);
}

// Screens

static void not_live(bool online, int minutes)
{
    fake_store.link = LINK_DOWN;
    fake_store.online = online;
    fake_store.heard_ms = plat_uptime_ms() - minutes * MIN * 1000;
    changed();
}

static void look_at_first_check(void)
{
    add_failing_checks();
    changed();
    tap(160, 170);
    tap(160, 70);
    open_check_details();
    changed();
}

static void new_incident(void)
{
    changed(); // the first board does not ring
    add_database_incident();
    fake_store.board.incidents[0].number = 43;
}

static void setup(void)
{
    fake_new_device();
    fake_networks();
}

static void overview_clear(void)
{
    fake_store.board.checks[CHECK_UP] = 125;
    fake_store.board.checks[CHECK_WARNING] = 3;
}

static void overview_incident(void)
{
    s_prefs.sound = false;
    ui_init(&s_prefs);
    add_three_incidents();
    fake_store.board.checks[CHECK_DOWN] = 12;
    fake_store.board.checks[CHECK_NO_DATA] = 1;
    fake_store.board.checks[CHECK_UP] = 115;
}

static void overview_acknowledged(void)
{
    add_incident(KIND_DEGRADED, "Checkout API", "", 185, true);
    fake_store.board.checks[CHECK_DEGRADED] = 1;
    fake_store.board.checks[CHECK_UP] = 127;
}

static void overview_extreme(void)
{
    for (int i = 0; i < LISTED_MAX; i++) {
        add_incident(KIND_DOWN, "Paris - Base de données", "Paris", 12 + i, i > 30);
    }
    fake_store.board.incidents_total = 128;
    fake_store.board.checks[CHECK_DOWN] = 1204;
    fake_store.board.checks[CHECK_UP] = 1796;
}

static void overview_failing(void)
{
    add_check(CHECK_DOWN, "Warehouse stock synchronisation with the partner portal in Clermont-Ferrand, EU", "http", 12);
    fake_store.board.checks[CHECK_DOWN] = 88;
    fake_store.board.checks[CHECK_NO_DATA] = 12;
    fake_store.board.checks[CHECK_UP] = 2900;
}

static void add_silent(const char *name, const char *type, const char *place, int minutes)
{
    board_t *board = &fake_store.board;
    add_check(CHECK_NO_DATA, name, type, minutes);
    snprintf(board->silent[board->silent_count - 1].place, sizeof(board->silent[0].place), "%s", place);
}

static void overview_no_data(void)
{
    add_silent("Nightly backup", "ssh", "Paris-1", 185);
    fake_store.board.checks[CHECK_UP] = 20;
}

static void silent_check(void)
{
    overview_no_data();
    fake_store.details = (check_details_t){
        .state = DETAILS_READY,
        .check = fake_store.board.silent[0],
        .message = "the backup of last night is there",
        .result = "Up",
        .target = "backup.acme.com",
        .regions = "@acme/office",
        .agent = "Paris-1",
        .agent_status = "offline",
        .checked = NOW - 185 * MIN,
        .duration_ms = 240,
        .period_s = 5 * MIN,
    };
    changed();
    tap(160, 100);
}

static void overview_no_data_many(void)
{
    add_silent("Nightly backup", "ssh", "Paris-1", 185);
    add_silent("Printer of the workshop", "icmp", "Paris-1", 185);
    add_silent("erp.acme.com", "http", "", 190);
    fake_store.board.checks[CHECK_NO_DATA] = 12;
    fake_store.board.checks[CHECK_UP] = 116;
}

static void silent_list(void)
{
    overview_no_data_many();
    changed();
    tap(160, 100);
}

static void overview_offline_clear(void)
{
    overview_clear();
    not_live(false, 12);
}

static void overview_offline_short(void)
{
    overview_clear();
    not_live(true, 1);
}

static void overview_heard(void)
{
    s_prefs.show_heard = true;
    ui_init(&s_prefs);
    overview_clear();
    changed();
    fake_store.heard_ms = plat_uptime_ms() - 11000;
}

static void overview_heard_reconnecting(void)
{
    s_prefs.sound = false;
    overview_heard();
    fake_store.link = LINK_DOWN;
    fake_store.heard_ms -= 32000;
}

static void overview_offline_incident(void)
{
    add_three_incidents();
    fake_store.board.checks[CHECK_DOWN] = 12;
    fake_store.board.checks[CHECK_UP] = 116;
    not_live(true, 4);
}

static void incidents_list(void)
{
    add_database_incident();
    add_incident(KIND_SLO_BURN, "api.acme.com /search", "", 47, false);
    add_incident(KIND_DEGRADED, "Checkout API", "Kansas City", 185, true);
    add_incident(KIND_MINOR, "Slow checkout for some customers", "", 25, true);
    for (int i = 4; i < LISTED_MAX; i++) {
        add_incident(KIND_DOWN, "mail.acme.com", "Paris", 100 + i, true);
    }
    fake_store.board.incidents_total = 60;
    changed();
    tap(160, 100);
}

static void incident_details(void)
{
    add_three_incidents();
    changed();
    tap(160, 100);
    tap(160, 70);
}

static void incident_resolved_offline(void)
{
    incident_details();
    board_t *board = &fake_store.board;
    board->incidents_total = --board->incidents_count;
    board->incidents[0] = board->incidents[2];
    changed();
    not_live(true, 3);
}

static void checks_list(void)
{
    add_failing_checks();
    add_others();
    changed();
    tap(160, 170);
    drag(160, 200, 100);
}

static void alert_burst(void)
{
    changed();
    static const char *const names[] = {"Checkout API", "Payment provider", "api.acme.com /search"};
    for (int i = 0; i < 12; i++) {
        add_incident(KIND_DEGRADED, names[i % 3], "", 0, false);
        fake_store.board.incidents[i].number = 60 - i;
    }
}

static void alert_banner(void)
{
    look_at_first_check();
    new_incident();
}

static void open_settings(int row)
{
    overview_clear();
    changed();
    tap(295, 20);
    if (row >= 4) {
        drag(160, 230, 20);
        drag(160, 230, 20);
    }
    if (row >= 0) {
        tap(160, row < 4 ? 66 + 56 * row - (row == 3 ? 8 : 0) : 240 - 30 - 56 * (6 - row));
    }
}

static void settings(void) { open_settings(-1); }
static void settings_sound(void) { open_settings(0); }
static void settings_brightness(void) { open_settings(1); }
static void settings_language(void) { open_settings(2); }
static void settings_wifi(void) { open_settings(3); }
static void settings_solidping(void) { open_settings(4); }
static void settings_updates(void) { open_settings(5); }
static void settings_about(void) { open_settings(6); }

static void update_frequency(void)
{
    settings_updates();
    tap(160, 74);
}

static void test_versions(void)
{
    settings_updates();
    tap(160, 126);
}

static void test_versions_on(void)
{
    test_versions();
    tap(160, 74);
}

static void updates_test(void)
{
    test_versions_on();
    tap(20, 20);
}

static void update_frequency_top(void)
{
    update_frequency();
    drag(160, 80, 230);
}

static void settings_solidping_heard(void)
{
    open_settings(4);
    tap(160, 158);
}

static void sign_out(void)
{
    open_settings(4);
    tap(160, 210);
}

static void updating(void)
{
    fake_store.update = (update_t){.possible = true, .installing = true, .version = "1.1.0", .percent = 42};
}

static void boot(void) { fake_store.loaded = false; }

static void access_lost(void)
{
    fake_store.access_lost = true;
    fake_store.signed_in = false;
}

static void setup_language(void) { setup(); }

static void setup_networks(void)
{
    setup();
    changed();
    ui_open(PAGE_NETWORKS, NULL);
    run(300);
}

static void setup_password(void)
{
    setup_networks();
    tap(160, 60);
    // "hunter2 ok": ten letters, the last one still visible.
    static const int keys[][2] = {{170, 140}, {210, 100}, {80, 100}, {230, 180}, {144, 100},
                                  {80, 100},  {272, 100}, {48, 100}, {16, 100},  {272, 100}};
    for (int i = 0; i < 10; i++) {
        tap(keys[i][0], keys[i][1]);
    }
}

static void setup_server(void)
{
    setup();
    strcpy(fake_store.ssid, "acme-office");
    fake_store.online = true;
}

static void setup_approve(void)
{
    setup_server();
    changed();
    fake_approval();
    tap(240, 210);
}

static void report_page(void)
{
    add_three_incidents();
    fake_store.board.checks[CHECK_DOWN] = 12;
    fake_store.board.checks[CHECK_UP] = 115;
    changed();
    two_fingers(160, 100, 2200);
}

static void report_sent(void)
{
    report_page();
    run(700);
    tap(244, 70);
    fake_store.report = STEP_DONE;
    changed();
}

// The other texts

static void overview_empty(void) { fake_store.link = LINK_POLLING; }

static void overview_reconnecting(void)
{
    add_three_incidents();
    for (int i = 0; i < 3; i++) {
        fake_store.board.incidents[i].acknowledged = plat_time() - 60;
    }
    fake_store.board.checks[CHECK_DEGRADED] = 27;
    fake_store.board.checks[CHECK_VALIDATING] = 2;
    fake_store.board.checks[CHECK_UP] = 100;
    fake_store.link = LINK_DOWN;
}

static void overview_one(void)
{
    add_incident(KIND_CRITICAL, "Payments refused", "", 4000, false);
    add_check(CHECK_DOWN, "api.acme.com /health", "http", 4000);
    fake_store.board.checks[CHECK_WARNING] = 5;
}

static void overview_validating(void)
{
    fake_store.board.checks[CHECK_VALIDATING] = 12;
    fake_store.board.checks[CHECK_UP] = 116;
}

static void incidents_none(void)
{
    overview_clear();
    changed();
    tap(80, 200);
}

static void incidents_kinds(void)
{
    add_incident(KIND_SLO_BURN, "api.acme.com /search", "Kansas City", 1500, false);
    add_incident(KIND_CRITICAL, "Payments refused", "", 1500, false);
    add_incident(KIND_MAJOR, "Checkout", "", 25, false);
    changed();
    tap(160, 100);
}

static void incident_declared(void)
{
    add_incident(KIND_MAJOR, "Payments refused", "", 1500, true);
    fake_store.board.incidents[0].escalated = plat_time() - 1200 * MIN;
    changed();
    tap(160, 100);
    tap(160, 70);
}

static void incident_slo(void)
{
    add_incident(KIND_SLO_BURN, "Checkout API", "Paris", 1500, false);
    changed();
    tap(160, 100);
    tap(160, 70);
}

static void checks_none(void)
{
    overview_clear();
    changed();
    tap(240, 200);
}

static void checks_others(void)
{
    add_others();
    changed();
    tap(240, 200);
}

static void check_details(details_state_t state, check_status_t status, const char *result)
{
    look_at_first_check();
    fake_store.details.state = state;
    fake_store.details.check.status = status;
    fake_store.details.check.since = plat_time() - 1500 * MIN;
    strcpy(fake_store.details.result, result);
    strcpy(fake_store.details.message, "");
    changed();
    drag(160, 220, 100);
}

static void check_gone(void) { check_details(DETAILS_GONE, CHECK_DOWN, ""); }
static void check_failed(void) { check_details(DETAILS_FAILED, CHECK_DOWN, ""); }
static void check_loading(void) { check_details(DETAILS_LOADING, CHECK_DOWN, ""); }
static void check_degraded(void) { check_details(DETAILS_READY, CHECK_DEGRADED, "Timeout"); }
static void check_validating(void) { check_details(DETAILS_READY, CHECK_VALIDATING, "Error"); }
static void check_warning(void) { check_details(DETAILS_READY, CHECK_WARNING, "Warning"); }
static void check_no_data(void) { check_details(DETAILS_READY, CHECK_NO_DATA, "Down"); }
static void check_up(void) { check_details(DETAILS_READY, CHECK_UP, "Up"); }

static void alert_reopened(void)
{
    add_three_incidents();
    changed();
    incident_t first = fake_store.board.incidents[2];
    fake_store.board.incidents_total = fake_store.board.incidents_count = 2;
    changed();
    fake_store.board.incidents[2] = first;
    fake_store.board.incidents_total = fake_store.board.incidents_count = 3;
}

static void alert_reopened_all(void)
{
    add_three_incidents();
    changed();
    fake_store.board.incidents_total = fake_store.board.incidents_count = 0;
    changed();
    fake_store.board.incidents_total = fake_store.board.incidents_count = 3;
}

static void alert_resolved(void)
{
    new_incident();
    changed();
    fake_store.board.incidents_total = fake_store.board.incidents_count = 0;
}

static void settings_sound_off(void)
{
    open_settings(0);
    tap(160, 70);
    tap(20, 20);
}

static void settings_offline(void)
{
    open_settings(3);
    not_live(false, 3);
}

static void updates(step_t step, int every_h, bool possible)
{
    settings_updates();
    fake_store.update = (update_t){.possible = possible, .every_h = every_h, .step = step, .version = "1.1.0"};
}

static void updates_manual(void) { updates(STEP_RUNNING, 0, true); }
static void updates_latest(void) { updates(STEP_DONE, 1, true); }
static void updates_refused(void) { updates(STEP_REFUSED, 48, true); }
static void updates_no_answer(void) { updates(STEP_NO_ANSWER, 96, true); }
static void updates_never(void) { updates(STEP_IDLE, 24, false); }

static void settings_never(void)
{
    updates_never();
    changed();
    tap(20, 20);
}

static void settings_manual(void)
{
    updates_manual();
    changed();
    tap(20, 20);
}

static void boot_slow(void)
{
    boot();
    fake_store.online = false;
    changed();
    run(31000);
}

static void boot_no_server(void)
{
    boot();
    changed();
    run(31000);
}

static void networks_none(void)
{
    setup_networks();
    fake_store.networks_count = 0;
}

static void networks_scan(void)
{
    setup_networks();
    fake_store.scan = STEP_RUNNING;
}

static void joining(step_t step)
{
    setup_networks();
    tap(160, 110);
    fake_store.join = step;
}

static void joining_runs(void) { joining(STEP_RUNNING); }
static void joining_fails(void) { joining(STEP_NO_ANSWER); }

static void password_wrong(void)
{
    setup_password();
    tap(280, 220);
    fake_store.join = STEP_REFUSED;
}

static void network_name(void)
{
    setup_networks();
    ui_open(PAGE_NETWORK_NAME, NULL);
}

static void server_address(void)
{
    setup_server();
    changed();
    tap(80, 210);
}

static void server_check(step_t step)
{
    setup_server();
    changed();
    ui_open(PAGE_SERVER_CHECK, NULL);
    fake_store.server_check = step;
}

static void server_check_runs(void) { server_check(STEP_RUNNING); }
static void server_check_foreign(void) { server_check(STEP_REFUSED); }
static void server_check_fails(void) { server_check(STEP_NO_ANSWER); }

static void approve_refused(void)
{
    setup_approve();
    fake_store.approval = STEP_REFUSED;
}

static void report_result(step_t step, int status)
{
    report_sent();
    fake_store.report = step;
    fake_store.report_status = status;
}

static void report_sending(void) { report_result(STEP_RUNNING, 0); }
static void report_waiting(void) { report_result(STEP_NO_ANSWER, 0); }
static void report_unavailable(void) { report_result(STEP_REFUSED, 404); }
static void report_too_many(void) { report_result(STEP_REFUSED, 429); }
static void report_refused(void) { report_result(STEP_REFUSED, 400); }

static const struct {
    const char *name;
    void (*show)(void);
} SCREENS[] = {
    {"overview-clear", overview_clear},
    {"overview-incident", overview_incident},
    {"overview-acknowledged", overview_acknowledged},
    {"overview-extreme", overview_extreme},
    {"overview-failing", overview_failing},
    {"overview-no-data", overview_no_data},
    {"overview-no-data-many", overview_no_data_many},
    {"overview-heard", overview_heard},
    {"overview-heard-reconnecting", overview_heard_reconnecting},
    {"overview-offline-short", overview_offline_short},
    {"overview-offline-clear", overview_offline_clear},
    {"overview-offline-incident", overview_offline_incident},
    {"incidents", incidents_list},
    {"incident", incident_details},
    {"incident-resolved-offline", incident_resolved_offline},
    {"checks", checks_list},
    {"check", look_at_first_check},
    {"check-silent", silent_check},
    {"checks-no-data", silent_list},
    {"alert", new_incident},
    {"alert-burst", alert_burst},
    {"alert-banner", alert_banner},
    {"settings", settings},
    {"settings-sound", settings_sound},
    {"settings-brightness", settings_brightness},
    {"settings-language", settings_language},
    {"settings-wifi", settings_wifi},
    {"settings-solidping", settings_solidping},
    {"settings-solidping-heard", settings_solidping_heard},
    {"settings-sign-out", sign_out},
    {"settings-updates", settings_updates},
    {"settings-update-frequency", update_frequency},
    {"settings-test-versions", test_versions},
    {"settings-test-versions-on", test_versions_on},
    {"updates-test", updates_test},
    {"settings-about", settings_about},
    {"updating", updating},
    {"boot", boot},
    {"access-lost", access_lost},
    {"setup-language", setup_language},
    {"setup-networks", setup_networks},
    {"setup-password", setup_password},
    {"setup-server", setup_server},
    {"setup-approve", setup_approve},
    {"report", report_page},
    {"report-sent", report_sent},
    {"overview-empty", overview_empty},
    {"overview-reconnecting", overview_reconnecting},
    {"overview-one", overview_one},
    {"overview-validating", overview_validating},
    {"incidents-none", incidents_none},
    {"incidents-kinds", incidents_kinds},
    {"incident-declared", incident_declared},
    {"incident-slo", incident_slo},
    {"checks-none", checks_none},
    {"checks-others", checks_others},
    {"check-gone", check_gone},
    {"check-failed", check_failed},
    {"check-loading", check_loading},
    {"check-degraded", check_degraded},
    {"check-validating", check_validating},
    {"check-warning", check_warning},
    {"check-no-data", check_no_data},
    {"check-up", check_up},
    {"alert-reopened", alert_reopened},
    {"alert-reopened-all", alert_reopened_all},
    {"alert-resolved", alert_resolved},
    {"settings-sound-off", settings_sound_off},
    {"settings-offline", settings_offline},
    {"settings-never", settings_never},
    {"settings-manual", settings_manual},
    {"update-frequency-top", update_frequency_top},
    {"updates-manual", updates_manual},
    {"updates-latest", updates_latest},
    {"updates-refused", updates_refused},
    {"updates-no-answer", updates_no_answer},
    {"updates-never", updates_never},
    {"boot-slow", boot_slow},
    {"boot-no-server", boot_no_server},
    {"networks-none", networks_none},
    {"networks-scan", networks_scan},
    {"joining", joining_runs},
    {"joining-fails", joining_fails},
    {"password-wrong", password_wrong},
    {"network-name", network_name},
    {"server-address", server_address},
    {"server-check", server_check_runs},
    {"server-foreign", server_check_foreign},
    {"server-unreachable", server_check_fails},
    {"approve-refused", approve_refused},
    {"report-sending", report_sending},
    {"report-waiting", report_waiting},
    {"report-unavailable", report_unavailable},
    {"report-too-many", report_too_many},
    {"report-refused", report_refused},
};

static void write_file(void *file, const void *data, size_t size) { fwrite(data, 1, size, file); }

static void start(void)
{
    lv_init();
    lv_tick_set_cb(get_tick);
    lv_display_t *display = lv_display_create(320, 240);
    lv_display_set_buffers(display, s_screen, NULL, sizeof(s_screen), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, flush);
    lv_indev_t *finger = lv_indev_create();
    lv_indev_set_type(finger, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(finger, read_finger);
    run(20000); // so that a touch is not recent

    fake_connected();
    fake_store.heard_ms += HOUR * 1000;
    ui_init(&s_prefs);
}

// Texts that do not fit

#define LABELS_MAX 300
#define NOT_CUT 0xFFFFFFFF // LV_LABEL_DOT_BEGIN_INV, that lv_label.c keeps to itself
#define SCREENS_COUNT (sizeof(SCREENS) / sizeof(SCREENS[0]))

// Whether each label of each screen fits, in English: the name of a check may be cut, there as in every language.
static bool (*s_english)[LABELS_MAX];

static bool overlaps(lv_obj_t *label)
{
    lv_obj_t *parent = lv_obj_get_parent(label);
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *other = lv_obj_get_child(parent, i);
        lv_area_t common;
        if (other != label && lv_obj_check_type(other, &lv_label_class) && lv_label_get_text(other)[0] != '\0' &&
            lv_area_intersect(&common, &label->coords, &other->coords) && lv_area_get_height(&common) > 6) {
            return true;
        }
    }
    return false;
}

static bool fits(lv_obj_t *label)
{
    lv_area_t *inside = &lv_obj_get_parent(label)->coords;
    return ((lv_label_t *)label)->dot_begin == NOT_CUT && label->coords.x1 >= inside->x1 &&
           label->coords.x2 <= inside->x2 && !overlaps(label);
}

static int check_labels(int screen, lv_obj_t *obj, int *index)
{
    int wrong = 0;
    if (lv_obj_check_type(obj, &lv_label_class) && *index < LABELS_MAX) {
        bool *english = &s_english[screen][(*index)++];
        if (s_prefs.language == LANG_ENGLISH) {
            *english = fits(obj);
        } else if (*english && !fits(obj)) {
            fprintf(stderr, "%s, %s: does not fit: %s\n", lang_name(s_prefs.language), SCREENS[screen].name,
                    lv_label_get_text(obj));
            wrong++;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        wrong += check_labels(screen, lv_obj_get_child(obj, i), index);
    }
    return wrong;
}

static void show(int index, const char *directory)
{
    start();
    SCREENS[index].show();
    changed();
    run(900);

    char path[300];
    snprintf(path, sizeof(path), "%s/%s.png", directory, SCREENS[index].name);
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        perror(path);
        exit(1);
    }
    png_encode(&s_screen[0][0], 320, 240, write_file, file);
    fclose(file);

    int labels = 0;
    int wrong = check_labels(index, lv_screen_active(), &labels);
    wrong += check_labels(index, lv_layer_top(), &labels);
    if (wrong > 0) {
        exit(1);
    }
}

// Taps

static void hold(int x, int y, int ms, int then_ms)
{
    s_finger = (lv_point_t){x, y};
    for (int i = 0; i < ms + then_ms; i++) {
        s_pressed = i < ms;
        s_ms++;
        lv_timer_handler();
    }
}

static void expect(const char *what, page_t page)
{
    if (ui_page() != page) {
        fprintf(stderr, "%s: page %d instead of %d\n", what, ui_page(), page);
        exit(1);
    }
}

// A finger can touch a page as soon as it opens, whatever the timers of LVGL were doing.
static void check_quick_taps(void)
{
    start();
    changed();
    for (int i = 0; i < 200; i++) {
        hold(295, 20, 60, 40);
        hold(20, 20, 60, 700 + i);
        expect("back, 40 ms after the page opened", PAGE_OVERVIEW);
    }

    fake_new_device();
    fake_networks();
    ui_restart();
    run(1000);
    hold(100, 66, 60, 700);
    expect("a language", PAGE_NETWORKS);
    hold(100, 66, 60, 700);
    expect("a network", PAGE_PASSWORD);
    s_scan_takes_time = true;
    hold(20, 20, 60, 50);
    fake_store.scan = STEP_DONE;
    fake_store.version++;
    run(50);
    hold(100, 66, 60, 100);
    expect("a network, 50 ms after it was found again", PAGE_PASSWORD);
}

// The only check that does not report opens at once, several open their list.
static void check_silent(void)
{
    start();
    silent_check();
    expect("the check that does not report", PAGE_CHECK);
    if (strcmp(ui_uid(), "c2-1") != 0) {
        fprintf(stderr, "the page of another check: %s\n", ui_uid());
        exit(1);
    }
    tap(20, 20);
    expect("back", PAGE_OVERVIEW);
    add_silent("erp.acme.com", "http", "", 190);
    changed();
    tap(160, 100);
    expect("the checks that do not report", PAGE_SILENT);
    tap(160, 70);
    expect("one of them", PAGE_CHECK);
}

// Two fingers

static void expect_that(const char *what, bool condition)
{
    if (!condition) {
        fprintf(stderr, "%s (page %d)\n", what, ui_page());
        exit(1);
    }
}

static bool is_violet(int red, int green, int blue) { return red > 0 && green == 0 && blue > red; }
static bool is_yellow(int red, int green, int blue) { return green > red / 2 && red > green && blue == 0; }

// Whether the light shows this colour at some time, and is off at another, in the 4 s of a blink.
static bool blinks(bool is_colour(int red, int green, int blue))
{
    bool on = false;
    bool off = false;
    for (int i = 0; i < 40; i++) {
        run(100);
        on |= is_colour(s_light >> 16, s_light >> 8 & 0xff, s_light & 0xff);
        off |= s_light == 0;
    }
    return on && off;
}

static bool blinks_violet(void) { return blinks(is_violet); }
static bool blinks_yellow(void) { return blinks(is_yellow); }

static bool shows(lv_obj_t *obj, const char *value)
{
    if (lv_obj_check_type(obj, &lv_label_class) && strcmp(lv_label_get_text(obj), value) == 0) {
        return true;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        if (shows(lv_obj_get_child(obj, i), value)) {
            return true;
        }
    }
    return false;
}

// The seconds since the server was last heard, a setting, then the sound, the brightness and the light of a lost
// connection.
static void check_heard(void)
{
    start();
    overview_clear();
    changed();
    fake_store.heard_ms = plat_uptime_ms();
    run(5500);
    expect_that("no seconds by default", !shows(lv_screen_active(), "5 s"));
    open_settings(4);
    expect("the settings of the server", PAGE_SOLIDPING);
    tap(160, 158);
    expect_that("the setting is on", ui_prefs.show_heard);
    tap(20, 20);
    tap(20, 20);
    expect("back", PAGE_OVERVIEW);
    fake_store.heard_ms = plat_uptime_ms();
    run(5500);
    expect_that("the seconds count", shows(lv_screen_active(), "5 s"));
    run(1000);
    expect_that("one by one", shows(lv_screen_active(), "6 s"));
    fake_store.heard_ms = plat_uptime_ms();
    run(100);
    expect_that("from 0 when the server is heard", shows(lv_screen_active(), "0 s"));

    run(50000);
    expect_that("nothing before 60 s", s_sounds == 0 && s_light == 0 && s_backlight == ui_prefs.brightness);
    run(11000);
    expect_that("not live after 60 s", ui_stale() && !ui_lost() && shows(lv_screen_active(), "Not live"));
    expect_that("with a sound", s_sounds == 1);
    expect_that("the brightness of an incident", s_backlight == ui_prefs.brightness_incident);
    expect_that("and a yellow light", blinks_yellow() && !blinks_violet());
    tap(295, 20);
    ui_open(PAGE_NETWORKS, NULL);
    run(1000);
    expect_that("not while someone sets up the network", s_backlight == ui_prefs.brightness && s_light == 0);
    ui_home(PAGE_OVERVIEW);
    run(120000);
    expect_that("lost after 3 minutes", ui_lost());
    expect_that("the light is violet", blinks_violet() && !blinks_yellow());
    expect_that("without another sound", s_sounds == 1);
    fake_store.heard_ms = plat_uptime_ms();
    run(1000);
    expect_that("until the server is heard", !ui_stale() && !blinks_violet() && s_backlight == ui_prefs.brightness);
    ui_prefs.sound = false;
    run(62000);
    expect_that("no sound when it is off", ui_stale() && s_sounds == 1);
    fake_store.heard_ms = plat_uptime_ms();
    ui_prefs.sound = true;
    run(62000);
    expect_that("a sound for the next loss", s_sounds == 2);

    fake_store.loaded = false;
    ui_home(PAGE_BOOT);
    run(100000);
    expect_that("no light while it starts", !blinks_violet());
    run(80000);
    expect_that("then the light of a lost connection", blinks_violet());
}

static void check_update_frequency(void)
{
    start();
    update_frequency();
    expect("the frequency of the updates", PAGE_UPDATE_FREQUENCY);
    drag(160, 220, 60);
    tap(160, 210);
    expect("a choice returns to the updates", PAGE_UPDATES);
    expect_that("the last one is 96 hours", fake_store.update.every_h == 96 && shows(lv_screen_active(), "Every 96 hours"));
    tap(160, 74);
    drag(160, 80, 230);
    tap(160, 114);
    expect_that("the second one is an hour", fake_store.update.every_h == 1 && shows(lv_screen_active(), "Every hour"));
    tap(160, 74);
    drag(160, 80, 230);
    tap(160, 66);
    expect_that("the first one turns them off", fake_store.update.every_h == 0 && shows(lv_screen_active(), "When you ask"));
}

static void check_test_versions(void)
{
    const update_t *update = &fake_store.update;
    start();
    test_versions_on();
    expect("the test versions", PAGE_TEST_VERSIONS);
    expect_that("a test comes with its reports", update->alpha && update->health);
    tap(160, 170);
    expect_that("the reports turn off alone", update->alpha && !update->health);
    tap(160, 170);
    tap(160, 74);
    expect_that("the reports go on without the test versions", !update->alpha && update->health);
}

static void check_language(void)
{
    start();
    fake_new_device();
    fake_networks();
    ui_restart();
    changed();
    expect("a new display asks for the language", PAGE_SETUP_LANGUAGE);
    tap(100, 114);
    expect("then for the network", PAGE_NETWORKS);
    expect_that("in that language", ui_prefs.language == LANG_FRENCH && strcmp(tr(T_NETWORK), "Réseau") == 0);
    tap(20, 20);
    expect("back changes it", PAGE_SETUP_LANGUAGE);

    fake_connected();
    ui_home(PAGE_OVERVIEW);
    changed();
    tap(295, 20);
    tap(160, 178);
    expect("the settings have it", PAGE_LANGUAGE);
    tap(100, 66);
    expect("a choice returns to them", PAGE_SETTINGS);
    expect_that("in the new language", ui_prefs.language == LANG_ENGLISH && strcmp(tr(T_NETWORK), "Network") == 0);

    prefs_t newer = PREFS_DEFAULT;
    newer.language = LANGUAGES;
    ui_init(&newer);
    expect_that("a language this firmware does not know is English", ui_prefs.language == LANG_ENGLISH);
}

// Two fingers

// Two incidents and failing checks, on the overview: every place under the fingers does something when clicked.
static void overview(void)
{
    start();
    add_three_incidents();
    fake_store.board.checks[CHECK_DOWN] = 12;
    fake_store.board.checks[CHECK_UP] = 115;
    changed();
    changed();
    expect("the overview", PAGE_OVERVIEW);
}

static void check_hold(void)
{
    overview();
    two_fingers(160, 100, 1000);
    expect("two fingers for 1 s click nothing", PAGE_OVERVIEW);
    hold(160, 100, 5000, 200);
    expect("one finger held is a click, never a report", PAGE_INCIDENTS);
    for (int i = 0; i < 20; i++) {
        tap(20 + i * 10, 220);
        drag(160, 200, 60);
    }
    expect_that("one finger that taps and scrolls never opens a report", ui_page() != PAGE_REPORT);
}

static void check_report(void)
{
    overview();
    two_fingers(160, 100, 2100);
    expect("two fingers for 2 s", PAGE_REPORT);
    expect_that("the page of the picture", strcmp(ui_report_page(), "overview") == 0);
    expect_that("a picture", ui_report_picture()[120 * 320 + 160] != 0);
    two_fingers(160, 100, 3000);
    expect("not from the report page itself", PAGE_REPORT);
    tap(20, 20);
    expect("back returns to the page", PAGE_OVERVIEW);
    expect_that("back sends nothing", s_reports == 0);

    two_fingers(300, 20, 2100); // over the gear
    expect("two fingers over a button", PAGE_REPORT);
    tap(20, 20);
    run(2000);
    ui_report(&s_screen[0][0]);
    run(50);
    tap(244, 70);
    expect("a reason touched at once", PAGE_REPORT);
    expect_that("sends nothing", s_reports == 0);
    run(700);
    tap(244, 164);
    expect("a reason sends", PAGE_REPORT_SENT);
    expect_that("that reason", s_reports == 1 && s_reason == REPORT_NOT_RESPONDING);
    static const struct {
        step_t step;
        int status;
    } RESULTS[] = {{STEP_DONE, 201},    {STEP_NO_ANSWER, 0},  {STEP_REFUSED, 404},
                   {STEP_REFUSED, 429}, {STEP_REFUSED, 413}, {STEP_REFUSED, 400}};
    for (size_t i = 0; i < sizeof(RESULTS) / sizeof(RESULTS[0]); i++) {
        fake_store.report = RESULTS[i].step;
        fake_store.report_status = RESULTS[i].status;
        changed();
        expect("a result stays on its page", PAGE_REPORT_SENT);
    }
    tap(160, 210);
    expect("Close returns to the page before the report", PAGE_OVERVIEW);

    two_fingers(160, 100, 2100);
    run(125000);
    expect("a report is dropped after 120 s", PAGE_OVERVIEW);
}

static void check_signed_out(void)
{
    start();
    fake_store.signed_in = fake_store.loaded = false;
    changed();
    expect("setup", PAGE_SERVER);
    two_fingers(160, 100, 2100);
    expect("a display that is not signed in can report", PAGE_REPORT);
    run(125000);
    expect("its report is dropped too", PAGE_SERVER);
}

static void check_access_lost(void)
{
    overview();
    fake_store.access_lost = true;
    changed();
    two_fingers(160, 100, 2100);
    changed();
    expect("lost access can be reported", PAGE_REPORT);
}

static void check_ignored(page_t page)
{
    start();
    fake_store.signed_in = fake_store.loaded = false;
    fake_store.ssid[0] = '\0';
    changed();
    if (page == PAGE_INSTALLING) {
        updating();
    } else {
        ui_home(page);
    }
    changed();
    expect("a page without report", page);
    two_fingers(160, 60, 3000);
    ui_report(&s_screen[0][0]);
    run(100);
    expect_that("ignores two fingers and the console", ui_page() != PAGE_REPORT);
}

static void check_password(void) { check_ignored(PAGE_PASSWORD); }
static void check_approve(void) { check_ignored(PAGE_APPROVE); }
static void check_installing(void) { check_ignored(PAGE_INSTALLING); }

static void check_alert(void)
{
    overview();
    run(20000);
    add_incident(KIND_DOWN, "mail.acme.com", "Paris", 0, false);
    fake_store.board.incidents[fake_store.board.incidents_count - 1].number = 50;
    changed();
    expect_that("a full alert", alert_is_full());
    two_fingers(80, 210, 2100); // over Dismiss
    expect("two fingers on an alert", PAGE_REPORT);
    expect_that("close it", !alert_is_open());

    run(20000);
    add_incident(KIND_DOWN, "shop.acme.com", "Paris", 0, false);
    fake_store.board.incidents[fake_store.board.incidents_count - 1].number = 51;
    changed();
    expect_that("a new incident is a banner over the report", alert_is_open() && !alert_is_full());
    expect("which stays", PAGE_REPORT);
}

// A slider under the first finger is released, not left pressed for ever.
static void check_slider(void)
{
    overview();
    tap(295, 20);
    tap(160, 126);
    expect("brightness", PAGE_BRIGHTNESS);
    two_fingers(100, 102, 2100);
    expect("over a slider", PAGE_REPORT);
    run(3000);
    expect_that("the slider let go of the brightness", s_backlight == ui_prefs.brightness_incident);
}

static const struct {
    const char *name;
    void (*run)(void);
} CHECKS[] = {
    {"quick taps", check_quick_taps}, {"language", check_language}, {"update frequency", check_update_frequency}, {"test versions", check_test_versions}, {"last contact", check_heard}, {"a check without data", check_silent},
    {"two fingers: the hold", check_hold}, {"report", check_report},
    {"report, signed out", check_signed_out}, {"report, access lost", check_access_lost},
    {"report, password", check_password}, {"report, approval", check_approve},
    {"report, update", check_installing}, {"report, alerts", check_alert}, {"report, slider", check_slider},
};

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <directory>\n", argv[0]);
        return 2;
    }
    s_english = mmap(NULL, SCREENS_COUNT * sizeof(*s_english), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (s_english == MAP_FAILED) {
        perror("mmap");
        return 1;
    }
    // The interface keeps its state in static variables: one process for each screen, and one for each check. Those of a
    // language run together. English comes first: the others are compared with it.
    int failed = 0;
    for (int language = 0; language <= LANGUAGES; language++) {
        int count = language < LANGUAGES ? SCREENS_COUNT : sizeof(CHECKS) / sizeof(CHECKS[0]);
        static const char *const names[LANGUAGES] = {"", "/fr", "/de", "/es", "/it", "/pt", "/pl", "/nl"};
        char directory[200];
        snprintf(directory, sizeof(directory), "%s%s", argv[1], language < LANGUAGES ? names[language] : "");
        mkdir(directory, 0777);
        pid_t children[SCREENS_COUNT];
        for (int i = 0; i < count; i++) {
            children[i] = fork();
            if (children[i] == 0) {
                if (language < LANGUAGES) {
                    s_prefs.language = language;
                    show(i, directory);
                } else {
                    CHECKS[i].run();
                }
                exit(0);
            }
        }
        for (int i = 0; i < count; i++) {
            int status = 1;
            waitpid(children[i], &status, 0);
            if (status != 0) {
                fprintf(stderr, "%s failed\n", language < LANGUAGES ? SCREENS[i].name : CHECKS[i].name);
                failed = 1;
            }
        }
    }
    return failed;
}
