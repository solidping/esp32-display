#pragma once

#include "store.h"

// The whole interface. Everything runs in the task that calls lv_timer_handler.
void ui_init(const prefs_t *prefs);

void ui_restart(void); // as after a power cut
