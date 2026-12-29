#pragma once

#include <stddef.h>
#include <stdint.h>

// Copies a text of the server, keeping what the fonts can show: no emoji, "?" for other alphabets.
void text_clean(char *out, size_t size, const char *in);

// "<1 min", "12 min", "3 h 5 min", "2 d 4 h", "16 d", in the language of the interface. Returns out.
char *text_duration(char *out, size_t size, int64_t seconds);

// "0" to "999", then "1k+" to "9k+".
char *text_count(char *out, size_t size, int count);
