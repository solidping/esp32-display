#pragma once

#include <stdbool.h>

// Looks for a new firmware a few minutes after the start, then every day, and installs it when nobody uses the
// display. A new firmware that cannot look for updates itself within CONFIG_DISPLAY_UPDATE_CONFIRM_S, or that
// restarts before it did, is given up: the display goes back to the previous one.
// The interface talks to it through plat.h, and reads state.update.
void update_init(void);
