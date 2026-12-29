// Draws the interface on a computer, without the display: `sim <directory>` writes one PNG for each screen, then checks
// that quick taps are not lost, and
// the two fingers that report a problem.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "fake.h"
#include "lvgl.h"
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
static report_reason_t s_reason;

// Platform

int64_t plat_uptime_ms(void) { return s_ms; }
int64_t plat_time(void) { return NOW; }
void plat_backlight(int percent, int ramp_ms) { s_backlight = percent; }
void plat_led(uint32_t rgb) {}
void plat_play(sound_t sound, int volume) {}
void plat_save_prefs(const prefs_t *prefs) {}
void plat_scan(void) { fake_store.scan = s_scan_takes_time ? STEP_RUNNING : fake_store.scan; }
void plat_join(const char *ssid, const char *password) {}
void plat_join_cancel(void) {}
void plat_check_server(const char *url) { fake_store.server_check = STEP_DONE; }
void plat_ask_access(void) {}
void plat_ask_access_cancel(void) {}
void plat_sign_out(void) {}
void plat_update(void) { fake_store.update.step = STEP_RUNNING; }
void plat_set_automatic_updates(bool on) { fake_store.update.automatic = on; }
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
    if (row >= 3) {
        drag(160, 220, 40);
    }
    if (row >= 0) {
        tap(160, row < 3 ? 70 + 56 * row : 240 - 30 - 56 * (5 - row));
    }
}

static void settings(void) { open_settings(-1); }
static void settings_sound(void) { open_settings(0); }
static void settings_brightness(void) { open_settings(1); }
static void settings_wifi(void) { open_settings(2); }
static void settings_solidping(void) { open_settings(3); }
static void settings_updates(void) { open_settings(4); }
static void settings_about(void) { open_settings(5); }

static void sign_out(void)
{
    open_settings(3);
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

static void setup_networks(void) { setup(); }

static void setup_password(void)
{
    setup();
    changed();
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
    {"overview-offline-clear", overview_offline_clear},
    {"overview-offline-incident", overview_offline_incident},
    {"incidents", incidents_list},
    {"incident", incident_details},
    {"incident-resolved-offline", incident_resolved_offline},
    {"checks", checks_list},
    {"check", look_at_first_check},
    {"check-no-data", silent_check},
    {"checks-no-data", silent_list},
    {"alert", new_incident},
    {"alert-burst", alert_burst},
    {"alert-banner", alert_banner},
    {"settings", settings},
    {"settings-sound", settings_sound},
    {"settings-brightness", settings_brightness},
    {"settings-wifi", settings_wifi},
    {"settings-solidping", settings_solidping},
    {"settings-sign-out", sign_out},
    {"settings-updates", settings_updates},
    {"settings-about", settings_about},
    {"updating", updating},
    {"boot", boot},
    {"access-lost", access_lost},
    {"setup-networks", setup_networks},
    {"setup-password", setup_password},
    {"setup-server", setup_server},
    {"setup-approve", setup_approve},
    {"report", report_page},
    {"report-sent", report_sent},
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
    {"quick taps", check_quick_taps}, {"a check without data", check_silent},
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
    // The interface keeps its state in static variables: one process for each screen, and one for the taps.
    int failed = 0;
    int count = sizeof(SCREENS) / sizeof(SCREENS[0]);
    int checks = sizeof(CHECKS) / sizeof(CHECKS[0]);
    for (int i = 0; i < count + checks; i++) {
        if (fork() == 0) {
            if (i < count) {
                show(i, argv[1]);
            } else {
                CHECKS[i - count].run();
            }
            exit(0);
        }
        int status;
        wait(&status);
        if (status != 0) {
            fprintf(stderr, "%s failed\n", i < count ? SCREENS[i].name : CHECKS[i - count].name);
            failed = 1;
        }
    }
    return failed;
}
