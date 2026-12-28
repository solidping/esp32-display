#pragma once

#include <stdbool.h>

#include "driver/i2c_master.h"

void touch_init(i2c_master_bus_handle_t bus);
int touch_read(int *x, int *y); // how many fingers (0 to 2), and where the first one is, in pixels of the screen
