#include "lang.h"

#include <stdio.h>
#include <string.h>

// A row without a text for each language does not compile.
static const char *const TEXT[TEXTS][LANGUAGES] = {
#define S(id, en, fr, de, es, it, pt, pl, nl) [id] = {en, fr, de, es, it, pt, pl, nl},
#include "strings.def"
#undef S
};

static language_t s_language;

void lang_set(int language)
{
    s_language = language >= 0 && language < LANGUAGES ? (language_t)language : LANG_ENGLISH;
}

const char *lang_name(language_t language)
{
    static const char *const names[LANGUAGES] = {
        "English", "Français", "Deutsch", "Español", "Italiano", "Português (Brasil)", "Polski", "Nederlands",
    };
    return names[language];
}

const char *tr(text_id_t id)
{
    return TEXT[id][s_language];
}

// 0: one, 1: few, 2: many.
static int plural(int count)
{
    if (count == 1 || (count == 0 && (s_language == LANG_FRENCH || s_language == LANG_PORTUGUESE))) {
        return 0;
    }
    int unit = count % 10;
    int teens = count % 100;
    return s_language == LANG_POLISH && (unit < 2 || unit > 4 || (teens >= 12 && teens <= 14)) ? 2 : 1;
}

char *tr_count(char *out, size_t size, text_id_t id, int count)
{
    const char *form = tr(id);
    for (int i = plural(count); i > 0 && strchr(form, '|') != NULL; i--) {
        form = strchr(form, '|') + 1;
    }
    char format[64];
    snprintf(format, sizeof(format), "%.*s", (int)strcspn(form, "|"), form);
    snprintf(out, size, format, count);
    return out;
}
