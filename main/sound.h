#pragma once

#include "driver/i2c_master.h"
#include "plat.h"

void sound_init(i2c_master_bus_handle_t bus);
void sound_play(sound_t sound, int volume); // returns at once
