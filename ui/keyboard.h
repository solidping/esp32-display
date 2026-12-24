#pragma once

#include "lvgl.h"

typedef enum { KEYBOARD_TEXT, KEYBOARD_PASSWORD, KEYBOARD_ADDRESS } keyboard_t;

// A page to type a text: title, field and keys. `value` holds the text, before and after. `shown`: a password
// starts in clear. OK, accepted from `least` characters, calls done.
void keyboard_page(lv_obj_t *root, keyboard_t kind, const char *title, bool error, char *value, size_t size, int least,
                   bool shown, void (*done)(void));
