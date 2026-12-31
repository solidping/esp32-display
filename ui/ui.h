#pragma once

#include "lvgl.h"
#include "store.h"

// The whole interface. Everything runs in the task that calls lv_timer_handler.
void ui_init(const prefs_t *prefs);

void ui_restart(void); // as after a power cut

const prefs_t *ui_get_prefs(void);
void ui_set_prefs(const prefs_t *prefs); // shows them at once, without saving them

#ifdef UI_SMALL
// The one button, as often as the interface runs. A press closes the alert or shows the next page, 5 s open the setup.
void ui_button(bool down);
#endif

// Report a problem. The finger of the panel, as LVGL must see it: points is how many fingers are down, screen what is
// shown (320x240 RGB565). Two fingers for 2 s open the report page. Returns whether LVGL sees a finger.
bool ui_finger(lv_indev_t *indev, int points, const uint16_t *screen);
void ui_report(const uint16_t *screen); // opens it at once
// What plat_report sends.
const uint16_t *ui_report_picture(void);
const char *ui_report_page(void); // "overview", "incidents"...
