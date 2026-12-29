#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "plat.h"

// The hardware. board.c is the Freenove display, board_qemu.c a computer.

void board_init(void (*on_drawn)(void)); // on_drawn runs in an interrupt
// Sends pixels (RGB565, high byte first) to the screen. They must stay there until on_drawn is called.
void board_draw(int x, int y, int width, int height, const void *pixels);
int board_touch(int *x, int *y); // how many fingers are down, 0 to 2. x and y: the first one.
void board_backlight(int percent, int ramp_ms);
void board_led(uint32_t rgb);
void board_play(sound_t sound, int volume);
