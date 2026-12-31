// Draws the interface of the small displays (UI_SMALL) on a computer: `sim-small <directory>` writes one PNG for each
// screen, in English, then the same in one directory for each other language. A text that is cut only in that language is
// an error. Then it checks what the button does.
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
#include "png.h"
#include "ui.h"

#define WIDTH 320
#define HEIGHT 172
#define NOW 1000000000
#define LABELS_MAX 60
#define NOT_CUT 0xFFFFFFFF // LV_LABEL_DOT_BEGIN_INV, that lv_label.c keeps to itself

static prefs_t s_prefs = PREFS_DEFAULT;
static uint32_t s_ms = 60000;
static uint16_t s_screen[HEIGHT][WIDTH];
static bool s_down;
static int s_asked;
static int s_setups;

int64_t plat_uptime_ms(void) { return s_ms; }
int64_t plat_time(void) { return NOW; }
void plat_backlight(int percent, int ramp_ms) {}
void plat_led(uint32_t rgb) {}
void plat_play(sound_t sound, int volume) {}
void plat_save_prefs(const prefs_t *prefs) {}
void plat_open_setup(void) { s_setups++; }
void plat_scan(void) {}
void plat_ask_access(void)
{
    s_asked++;
    fake_store.approval = STEP_RUNNING;
}
void plat_ask_access_cancel(void) {}
void plat_open_check(const char *uid) {}

static uint32_t get_tick(void) { return s_ms; }

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels) { lv_display_flush_ready(display); }

static void run(int ms)
{
    for (int i = 0; i < ms; i += 10) {
        s_ms += 10;
        ui_button(s_down);
        lv_timer_handler();
    }
}

static void press(int ms)
{
    s_down = true;
    run(ms);
    s_down = false;
    run(300);
}

static void presses(int count)
{
    for (int i = 0; i < count; i++) {
        press(100);
    }
}

static void changed(void)
{
    fake_store.version++;
    run(700);
}

static void start(void)
{
    static bool created;
    if (!created) {
        created = true;
        lv_init();
        lv_tick_set_cb(get_tick);
        lv_display_t *display = lv_display_create(WIDTH, HEIGHT);
        lv_display_set_buffers(display, s_screen, NULL, sizeof(s_screen), LV_DISPLAY_RENDER_MODE_DIRECT);
        lv_display_set_flush_cb(display, flush);
    }
    fake_connected();
    fake_store.heard_ms = plat_uptime_ms();
    ui_init(&s_prefs);
    run(20000); // the last press is long ago
    fake_store.heard_ms = plat_uptime_ms();
}

// Screens

static void not_live(bool online, int minutes)
{
    changed();
    fake_store.link = LINK_DOWN;
    fake_store.online = online;
    fake_store.heard_ms = plat_uptime_ms() - minutes * 60000;
}

static void starting(void)
{
    fake_store.loaded = false;
    ui_restart();
}

static void starting_long(void)
{
    starting();
    fake_store.online = false;
    run(31000);
}

static void hotspot(void)
{
    fake_new_device();
    fake_store.hotspot = true;
    strcpy(fake_store.hotspot_name, "SolidPing-A71C");
    ui_restart();
}

static void hotspot_opening(void)
{
    hotspot();
    fake_store.hotspot_name[0] = '\0';
}

static void hotspot_joining(void)
{
    hotspot();
    fake_store.join = STEP_RUNNING;
}

static void hotspot_server(void)
{
    hotspot();
    fake_store.join = STEP_DONE;
    fake_store.server_check = STEP_RUNNING;
}

static void approve(void)
{
    fake_new_device();
    strcpy(fake_store.ssid, "acme-office");
    fake_store.online = true;
    fake_approval();
    ui_restart();
}

static void approve_refused(void)
{
    approve();
    fake_store.approval = STEP_REFUSED;
}

static void approve_no_answer(void)
{
    approve();
    fake_store.approval = STEP_NO_ANSWER;
}

static void access_lost(void)
{
    fake_store.signed_in = false;
    fake_store.access_lost = true;
}

static void clear(void)
{
    fake_store.board.checks[CHECK_UP] = 125;
    fake_store.board.checks[CHECK_WARNING] = 3;
}

static void empty(void) {}

static void incidents(void)
{
    add_three_incidents();
    fake_store.board.checks[CHECK_DOWN] = 12;
    fake_store.board.checks[CHECK_NO_DATA] = 1;
    fake_store.board.checks[CHECK_UP] = 115;
    changed();
    changed();
    run(61000); // no alert
    fake_store.heard_ms = plat_uptime_ms();
}

static void acknowledged(void)
{
    add_incident(KIND_DEGRADED, "Checkout API", "", 185, true);
    fake_store.board.checks[CHECK_DEGRADED] = 1;
    fake_store.board.checks[CHECK_UP] = 127;
}

static void extreme(void)
{
    for (int i = 0; i < LISTED_MAX; i++) {
        add_incident(KIND_DOWN, "Paris - Base de données", "Paris", 12 + i, false);
    }
    fake_store.board.incidents_total = 128;
    fake_store.board.checks[CHECK_DOWN] = 1204;
    fake_store.board.checks[CHECK_UP] = 1796;
}

static void failing(void)
{
    add_failing_checks();
    add_others();
}

static void silent(void)
{
    add_check(CHECK_NO_DATA, "Nightly backup", "ssh", 185);
    fake_store.board.checks[CHECK_UP] = 20;
}

static void clear_not_live(void)
{
    clear();
    not_live(false, 2);
}

static void clear_lost(void)
{
    clear();
    not_live(true, 12);
}

static void incidents_lost(void)
{
    incidents();
    not_live(true, 4);
}

static void incident(void)
{
    incidents();
    presses(1);
}

static void incident_acknowledged(void)
{
    incidents();
    presses(3);
}

static void incident_resolved(void)
{
    incident();
    board_t *board = &fake_store.board;
    board->incidents_total = --board->incidents_count;
    memmove(&board->incidents[0], &board->incidents[1], board->incidents_count * sizeof(incident_t));
}

static void incident_lost(void)
{
    incident();
    not_live(true, 4);
}

static void checks(void)
{
    failing();
    changed();
    presses(1);
}

static void checks_more(void)
{
    for (int i = 0; i < LISTED_MAX; i++) {
        add_check(i % 2 ? CHECK_DOWN : CHECK_DEGRADED, "api.acme.com /search", "http", 12 + i);
    }
    fake_store.board.checks[CHECK_DOWN] = 40;
    changed();
    presses(2);
}

static void checks_silent(void)
{
    silent();
    changed();
    presses(1);
}

static void checks_others(void)
{
    add_others();
    changed();
    presses(1);
    while (strncmp(ui_uid(), "o", 1) != 0) {
        presses(1);
    }
}

static void about(void)
{
    changed();
    presses(1);
}

static void alert(void)
{
    changed(); // the first board does not ring
    add_database_incident();
    changed();
    run(1000); // after the blinks
}

static void alert_degraded(void)
{
    changed();
    add_incident(KIND_DEGRADED, "Checkout API", "Kansas City", 1, false);
    changed();
    run(1000);
}

static void alert_several(void)
{
    changed();
    add_three_incidents();
    changed();
    run(1000);
}

static void alert_long(void)
{
    alert();
    snprintf(fake_store.board.incidents[0].name, NAME_SIZE,
             "Warehouse stock synchronisation with the partner portal in Clermont-Ferrand, EU");
}

static void alert_banner(void)
{
    changed();
    presses(1);
    add_database_incident();
}

static void alert_resolved(void)
{
    alert();
    fake_store.board.incidents_count = fake_store.board.incidents_total = 0;
}

static void updating(void)
{
    fake_store.update.installing = true;
    fake_store.update.percent = 42;
    strcpy(fake_store.update.version, "1.1.0");
}

static const struct {
    const char *name;
    void (*show)(void);
} SCREENS[] = {
    {"boot", starting},
    {"boot-long", starting_long},
    {"setup-opening", hotspot_opening},
    {"setup-hotspot", hotspot},
    {"setup-joining", hotspot_joining},
    {"setup-server", hotspot_server},
    {"approve", approve},
    {"approve-refused", approve_refused},
    {"approve-no-answer", approve_no_answer},
    {"access-lost", access_lost},
    {"overview-clear", clear},
    {"overview-empty", empty},
    {"overview-incidents", incidents},
    {"overview-acknowledged", acknowledged},
    {"overview-extreme", extreme},
    {"overview-failing", failing},
    {"overview-silent", silent},
    {"overview-not-live", clear_not_live},
    {"overview-lost", clear_lost},
    {"overview-incidents-lost", incidents_lost},
    {"incident", incident},
    {"incident-acknowledged", incident_acknowledged},
    {"incident-resolved", incident_resolved},
    {"incident-lost", incident_lost},
    {"checks", checks},
    {"checks-more", checks_more},
    {"checks-silent", checks_silent},
    {"checks-others", checks_others},
    {"about", about},
    {"alert", alert},
    {"alert-degraded", alert_degraded},
    {"alert-several", alert_several},
    {"alert-long", alert_long},
    {"alert-banner", alert_banner},
    {"alert-resolved", alert_resolved},
    {"updating", updating},
};
#define COUNT ((int)(sizeof(SCREENS) / sizeof(SCREENS[0])))

static bool (*s_english)[LABELS_MAX]; // shared by the processes: which labels fit in English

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

static void write_file(void *user, const void *data, size_t size) { fwrite(data, 1, size, user); }

static void show(int index, const char *directory)
{
    start();
    SCREENS[index].show();
    changed();
    run(900);
    char path[400];
    snprintf(path, sizeof(path), "%s/%s.png", directory, SCREENS[index].name);
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        perror(path);
        exit(1);
    }
    png_encode(&s_screen[0][0], WIDTH, HEIGHT, write_file, file);
    fclose(file);
    int labels = 0;
    int wrong = check_labels(index, lv_screen_active(), &labels) + check_labels(index, lv_layer_top(), &labels);
    exit(wrong > 0);
}

// The button

static void expect(const char *what, bool condition)
{
    if (!condition) {
        fprintf(stderr, "%s (page %d %s)\n", what, ui_page(), ui_uid());
        exit(1);
    }
}

static void check_pages(void)
{
    start();
    incidents();
    add_failing_checks();
    changed();
    expect("the overview", ui_page() == PAGE_OVERVIEW);
    for (int i = 0; i < 3; i++) {
        presses(1);
        expect("each incident", ui_page() == PAGE_INCIDENT && strcmp(ui_uid(), fake_store.board.incidents[i].uid) == 0);
    }
    presses(1);
    expect("the failing checks", ui_page() == PAGE_CHECKS && strcmp(ui_uid(), "f0") == 0);
    while (ui_page() == PAGE_CHECKS) {
        presses(1);
    }
    expect("the last page", ui_page() == PAGE_ABOUT);
    presses(1);
    expect("then the overview", ui_page() == PAGE_OVERVIEW);

    presses(2);
    fake_store.heard_ms = plat_uptime_ms() + 200000;
    run(110000);
    expect("still there after 110 s", ui_page() == PAGE_INCIDENT);
    run(11000);
    expect("the overview after 2 minutes", ui_page() == PAGE_OVERVIEW);

    press(1500);
    expect("too long for a press, too short for the setup", ui_page() == PAGE_OVERVIEW && s_setups == 0);
    press(10);
    expect("a bounce", ui_page() == PAGE_OVERVIEW);
    press(5200);
    expect("5 s open the setup, once", s_setups == 1 && ui_page() == PAGE_OVERVIEW);
}

static void check_alert(void)
{
    start();
    alert();
    expect("an alert", alert_is_full());
    presses(1);
    expect("a press closes it and nothing else", !alert_is_open() && ui_page() == PAGE_OVERVIEW);
    presses(1);
    expect("the next one shows the incident", ui_page() == PAGE_INCIDENT);
}

static void check_setup(void)
{
    start();
    hotspot();
    changed();
    expect("the hotspot", ui_page() == PAGE_HOTSPOT);
    presses(1);
    run(400000);
    expect("stays", ui_page() == PAGE_HOTSPOT);
    approve();
    fake_store.approval_code[0] = '\0';
    changed();
    expect("the approval", ui_page() == PAGE_APPROVE && s_asked == 1);
    presses(1);
    expect("a press does nothing while it waits", s_asked == 1);
    fake_store.approval = STEP_NO_ANSWER;
    changed();
    presses(1);
    expect("and asks again when it failed", s_asked == 2);
    fake_connected();
    fake_store.heard_ms = plat_uptime_ms();
    fake_store.approval = STEP_DONE;
    changed();
    changed();
    expect("then the overview", ui_page() == PAGE_OVERVIEW);
    fake_store.hotspot = true;
    changed();
    expect("the setup again", ui_page() == PAGE_HOTSPOT);
    run(400000);
    expect("for as long as it is open", ui_page() == PAGE_HOTSPOT);
    fake_store.hotspot = false;
    fake_store.heard_ms = plat_uptime_ms();
    changed();
    expect("closed without a change", ui_page() == PAGE_OVERVIEW);
    access_lost();
    changed();
    expect("no access any more", ui_page() == PAGE_ACCESS_LOST);
    presses(1);
    expect("a press asks for it", ui_page() == PAGE_APPROVE && s_asked == 3);
}

static int wait_all(void)
{
    int failed = 0;
    int status;
    while (wait(&status) > 0) {
        failed += status != 0;
    }
    return failed;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <directory>\n", argv[0]);
        return 2;
    }
    s_english = mmap(NULL, COUNT * sizeof(*s_english), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    int failed = 0;
    for (int language = 0; language < LANGUAGES; language++) {
        char directory[300];
        static const char *const names[LANGUAGES] = {"", "/fr", "/de", "/es", "/it", "/pt", "/pl", "/nl"};
        s_prefs.language = language;
        snprintf(directory, sizeof(directory), "%s%s", argv[1], names[language]);
        mkdir(directory, 0777);
        for (int i = 0; i < COUNT; i++) {
            if (fork() == 0) {
                show(i, directory);
            }
        }
        failed += wait_all();
    }
    s_prefs.language = LANG_ENGLISH;
    void (*const checks[])(void) = {check_pages, check_alert, check_setup};
    for (size_t i = 0; i < sizeof(checks) / sizeof(checks[0]); i++) {
        if (fork() == 0) {
            checks[i]();
            exit(0);
        }
    }
    failed += wait_all();
    printf("%d screens in %d languages, %d failed\n", COUNT, LANGUAGES, failed);
    return failed > 0;
}
