#pragma once

#include <stddef.h>

// The languages of the interface. The texts: strings.def.

typedef enum {
    LANG_ENGLISH, // 0: what a display that never chose has
    LANG_FRENCH,
    LANG_GERMAN,
    LANG_SPANISH,
    LANG_ITALIAN,
    LANG_PORTUGUESE,
    LANG_POLISH,
    LANG_DUTCH,
    LANGUAGES,
    // A new one goes at the end: the number is saved.
} language_t;

typedef enum {
#define S(id, ...) id,
#include "strings.def"
#undef S
    TEXTS,
} text_id_t;

void lang_set(int language); // English when it is not one of them
const char *lang_name(language_t language); // in itself: "Français"

const char *tr(text_id_t id);
// The form of a plural that goes with count, which is the only argument of its format. Returns out.
char *tr_count(char *out, size_t size, text_id_t id, int count);
