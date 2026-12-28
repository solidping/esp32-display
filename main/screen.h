#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "store.h"

#define SCREEN_WIDTH 320
#define SCREEN_HEIGHT 240
#define SCREEN_PIXELS (SCREEN_WIDTH * SCREEN_HEIGHT)

// Draws the interface and reads the finger, in its own task.
void screen_init(const prefs_t *prefs);

int screen_idle_ms(void);                // since the last touch
unsigned screen_frame(void);             // goes up with each change of the picture
void screen_copy(uint16_t *pixels);
void screen_touch(int x, int y, bool down);
void screen_report(void); // opens the report page, as two fingers do // a finger that is not there. The real one wins.
