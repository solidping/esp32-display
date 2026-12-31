#pragma once

#include "lvgl.h"
#include "plat.h"
#include "ring.h"
#include "text.h"
#include "widgets.h"

// Shared by the files of the interface. A page is a function that draws the store: it is called again, on an
// empty screen, each time what it shows changes.

typedef enum {
    PAGE_BOOT,
    PAGE_OVERVIEW,
    PAGE_INCIDENTS,
    PAGE_CHECKS,
    PAGE_SILENT, // the checks without data
    PAGE_INCIDENT, // uid
    PAGE_CHECK,    // uid
    PAGE_SETTINGS,
    PAGE_SOUND,
    PAGE_BRIGHTNESS,
    PAGE_LANGUAGE,
    PAGE_WIFI,
    PAGE_SOLIDPING,
    PAGE_SIGN_OUT,
    PAGE_UPDATES,
    PAGE_UPDATE_FREQUENCY,
    PAGE_TEST_VERSIONS,
    PAGE_ABOUT,
    PAGE_REPORT,      // a problem with the display, over any page
    PAGE_REPORT_SENT, // what became of it
    PAGE_INSTALLING, // an update: the display restarts at the end
    PAGE_ACCESS_LOST,
    PAGE_NETWORKS, // from here on, the pages of the setup
    PAGE_SETUP_LANGUAGE, // comes before the networks on a new display
    PAGE_HOTSPOT, // the setup from a phone (UI_SMALL)
    PAGE_NETWORK_NAME,
    PAGE_PASSWORD,
    PAGE_JOINING,
    PAGE_SERVER,
    PAGE_SERVER_ADDRESS,
    PAGE_SERVER_CHECK,
    PAGE_APPROVE,
    PAGES,
} page_t;

void page_boot(lv_obj_t *root);
void page_overview(lv_obj_t *root);
void page_incidents(lv_obj_t *root);
void page_checks(lv_obj_t *root); // UI_SMALL: uid is the list and the first row
void page_silent(lv_obj_t *root);
void page_incident(lv_obj_t *root);
void page_check(lv_obj_t *root);
void page_settings(lv_obj_t *root);
void page_sound(lv_obj_t *root);
void page_brightness(lv_obj_t *root);
void page_language(lv_obj_t *root); // of the settings and of the setup
void page_wifi(lv_obj_t *root);
void page_solidping(lv_obj_t *root);
void page_sign_out(lv_obj_t *root);
void page_updates(lv_obj_t *root);
void page_update_frequency(lv_obj_t *root);
void page_test_versions(lv_obj_t *root);
void page_about(lv_obj_t *root);
void page_report(lv_obj_t *root);
void page_report_sent(lv_obj_t *root);
void page_installing(lv_obj_t *root);
void page_access_lost(lv_obj_t *root);
void page_networks(lv_obj_t *root);
void page_hotspot(lv_obj_t *root);
void page_network_name(lv_obj_t *root);
void page_password(lv_obj_t *root);
void page_joining(lv_obj_t *root);
void page_server(lv_obj_t *root);
void page_server_address(lv_obj_t *root);
void page_server_check(lv_obj_t *root);
void page_approve(lv_obj_t *root);

// Navigation. The change happens at the next tick, never inside the event of a widget.
void ui_open(page_t page, const char *uid); // back returns here. uid may be NULL.
void ui_replace(page_t page);               // back returns to the page before this one
void ui_back(void);
void ui_back_to(page_t page);
void ui_home(page_t page); // forgets where we were
void ui_redraw(void);
int64_t ui_page_age_ms(void);
page_t ui_page(void);
bool ui_has_back(void);
const char *ui_uid(void); // of the page
void on_back(lv_event_t *event);
void on_open(lv_event_t *event); // user data: the page_t

extern prefs_t ui_prefs;
void ui_prefs_changed(void); // saves them, a little later
void ui_try_brightness(int percent); // shows it while its slider moves. 0: released.

uint32_t ui_update_color(void); // of the light and of the page during an update: changes twice a second

bool ui_stale(void);                      // the data is too old to be trusted
bool ui_lost(void);                       // for so long that the connection counts as lost
char *ui_age(char *out, size_t size);     // of the data: "12 min"
char *ui_since(char *out, size_t size, int64_t time); // text_duration since then

// Parts shared by the pages.
#define HEADER 40
#define CONTENT_Y 44
lv_obj_t *header(lv_obj_t *root, const char *title);
lv_obj_t *scroll_area(lv_obj_t *root); // under the header. Its position survives a redraw.
void scroll_row(lv_obj_t *row, const char *uid); // keeps this row in place when others come and go above it
const char *scroll_row_uid(lv_obj_t *row);
void stale_strip(lv_obj_t *root);
void overview_tick(void); // counts the seconds since the server was last heard
// A page with one big icon, or a spinner without one. The second button is the main one; without label: no button.
void message(lv_obj_t *root, const char *symbol, const char *title, const char *details);
void message_buttons(lv_obj_t *root, const char *left, lv_event_cb_t on_left, const char *right, lv_event_cb_t on_right);

#ifdef UI_SMALL
// One button and no touch: the pages come one after the other.
void next_page(void);
#endif

// Alerts, over any page.
void alert_board(const board_t *board); // called for each new board
void alert_tick(void);
bool alert_is_open(void);
bool alert_is_full(void);
int alert_dim(void); // brightness factor in percent, for the blink of a new alert
uint32_t alert_color(void);
void alert_reset(void); // the next board does not ring
void alert_dismiss(void);
