#pragma once

#include <stddef.h>
#include <stdint.h>

// Writes RGB565 pixels as a PNG, without compression. One line at a time: needs little memory.
typedef void (*png_write_t)(void *user, const void *data, size_t size);
void png_encode(const uint16_t *pixels, int width, int height, png_write_t write, void *user);
