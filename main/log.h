#pragma once

#include <stddef.h>

// Keeps the last lines of the log in memory, for whoever plugs in, or looks from afar, after something happened.
void log_init(void);
size_t log_copy(char *out, size_t size); // returns the length, without the final zero

// An answer on the console, whole lines: the log of the other tasks does not write in the middle.
void log_answer(const char *format, ...) __attribute__((format(printf, 1, 2)));

#define LOG_SIZE 16384
