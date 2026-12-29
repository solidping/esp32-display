#pragma once

#include "lvgl.h"
#include "store.h"

// The whole interface. Everything runs in the task that calls lv_timer_handler.
void ui_init(const prefs_t *prefs);

void ui_restart(void); // as after a power cut

// Report a problem. The finger of the panel, as LVGL must see it: points is how many fingers are down, screen what is
// shown (320x240 RGB565). Two fingers for 2 s open the report page. Returns whether LVGL sees a finger.
bool ui_finger(lv_indev_t *indev, int points, const uint16_t *screen);
void ui_report(const uint16_t *screen); // opens it at once
// What plat_report sends.
const uint16_t *ui_report_picture(void);
const char *ui_report_page(void); // "overview", "incidents"...
