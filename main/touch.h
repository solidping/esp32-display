#pragma once

#include <stdbool.h>

#include "driver/i2c_master.h"

void touch_init(i2c_master_bus_handle_t bus);
bool touch_read(int *x, int *y); // where the finger is, in pixels of the screen
