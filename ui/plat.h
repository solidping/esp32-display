#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "store.h"

// What the interface needs from the machine it runs on: the display (main/) or the simulator (sim/).
// None of these calls waits. Results come back through the store.

int64_t plat_uptime_ms(void);
int64_t plat_time(void); // Unix seconds

// The caller of ui_init and lv_timer_handler holds the lock of the store: the interface reads it freely.
const store_t *plat_store(void);

void plat_backlight(int percent, int ramp_ms);
void plat_led(uint32_t rgb);

typedef enum { SOUND_RED, SOUND_ORANGE, SOUND_START, SOUND_LOST } sound_t;
void plat_play(sound_t sound, int volume);

void plat_save_prefs(const prefs_t *prefs);

// Each of these sets its step of the store to STEP_RUNNING before it returns.
void plat_open_setup(void);  // UI_SMALL, from a phone: store.hotspot, a little later
void plat_scan(void);        // store.scan
void plat_join(const char *ssid, const char *password); // store.join
void plat_join_cancel(void);
void plat_check_server(const char *url); // store.server_check, then store.server
void plat_ask_access(void);              // store.approval, then store.signed_in
void plat_ask_access_cancel(void);
void plat_sign_out(void);

void plat_update(void); // looks for a new version and installs it: store.update
void plat_set_update_frequency(int every_h); // store.update.every_h
void plat_set_test_versions(bool alpha, bool health); // store.update.alpha, store.update.health

typedef enum { REPORT_LOOKS_WRONG, REPORT_WRONG_DATA, REPORT_NOT_RESPONDING, REPORT_OTHER, REPORT_REASONS } report_reason_t;
// Sends the picture of ui_report_picture and the page of ui_report_page: store.report.
void plat_report(report_reason_t reason);

void plat_open_check(const char *uid); // keeps store.details up to date. NULL: no check is open.

const char *plat_version(void);
const char *plat_name(void); // on the network
int plat_free_memory(void);
