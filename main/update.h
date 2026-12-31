#pragma once

#include <stdbool.h>

// Looks for a new firmware a few minutes after the start, then every day, and installs it when nobody uses the
// display. A new firmware that cannot look for updates itself within CONFIG_DISPLAY_UPDATE_CONFIRM_S, or that
// restarts within CONFIG_DISPLAY_UPDATE_KEEP_S, goes back to the previous one, which tries it once more, then gives it up.
// The interface talks to it through plat.h, and reads state.update.
void update_init(void);

// The running firmware is new: a restart now would go back to the previous one.
bool update_is_on_trial(void);

// How many times this display installed a version: more than once when it went back in between.
int update_tries(const char *version);

// The newer version that this display gave up, or an empty text.
void update_given_up(char out[32]);
