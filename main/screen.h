#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "sdkconfig.h"
#include "store.h"

#define SCREEN_WIDTH 320
#ifdef CONFIG_DISPLAY_SMALL
#define SCREEN_HEIGHT 172
#else
#define SCREEN_HEIGHT 240
#endif
#define SCREEN_PIXELS (SCREEN_WIDTH * SCREEN_HEIGHT)

// Draws the interface and reads the finger, in its own task.
void screen_init(const prefs_t *prefs);

int screen_idle_ms(void);                // since the last touch
unsigned screen_frame(void);             // goes up with each change of the picture
#ifdef CONFIG_DISPLAY_SMALL
void screen_set_prefs(const prefs_t *prefs); // shows them, without saving them
void screen_press(int ms); // the button, without a finger
#else
void screen_copy(uint16_t *pixels);
void screen_report(void); // opens the report page, as two fingers do
void screen_touch(int x, int y, bool down); // a finger that is not there. The real one wins.
#endif
