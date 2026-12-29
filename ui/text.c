#include "text.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "lang.h"

// Reads one UTF-8 character. A broken one counts as one unknown character per byte.
static uint32_t next(const unsigned char **in)
{
    const unsigned char *c = *in;
    int extra = c[0] < 0x80 ? 0 : (c[0] & 0xe0) == 0xc0 ? 1 : (c[0] & 0xf0) == 0xe0 ? 2 : (c[0] & 0xf8) == 0xf0 ? 3 : -1;
    *in += 1;
    if (extra < 0) {
        return 0xfffd;
    }
    uint32_t code = extra == 0 ? c[0] : c[0] & (0x3f >> extra);
    for (int i = 1; i <= extra; i++) {
        if ((c[i] & 0xc0) != 0x80) {
            return 0xfffd;
        }
        code = code << 6 | (c[i] & 0x3f);
    }
    *in += extra;
    return code;
}

// The same ranges as in scripts/fonts.sh.
static bool has_glyph(uint32_t code)
{
    return (code >= 0x20 && code <= 0x7e) || (code >= 0xa0 && code <= 0x17f) || code == 0x2013 || code == 0x2014 ||
           code == 0x2018 || code == 0x2019 || code == 0x201c || code == 0x201d || code == 0x201e || code == 0x2022 || code == 0x2026 ||
           code == 0x20ac;
}

static bool is_decoration(uint32_t code)
{
    return code >= 0x1f000 || (code >= 0x2190 && code <= 0x2bff) || (code >= 0xfe00 && code <= 0xfe0f) ||
           (code >= 0x200b && code <= 0x200f) || code == 0x20e3;
}

void text_clean(char *out, size_t size, const char *in)
{
    const unsigned char *c = (const unsigned char *)in;
    size_t len = 0;
    while (*c != '\0') {
        const unsigned char *start = c;
        uint32_t code = next(&c);
        size_t bytes = c - start;
        if (is_decoration(code)) {
            continue;
        }
        if (code < 0x20) {
            code = ' ';
        }
        if (code == ' ' && (len == 0 || out[len - 1] == ' ')) {
            continue; // also what an emoji leaves behind
        }
        bool known = has_glyph(code);
        if (len + (known ? bytes : 1) >= size) {
            break;
        }
        if (known && code != ' ') {
            memcpy(out + len, start, bytes);
            len += bytes;
        } else {
            out[len++] = known ? ' ' : '?';
        }
    }
    if (len > 0 && out[len - 1] == ' ') {
        len--;
    }
    out[len] = '\0';
}

char *text_duration(char *out, size_t size, int64_t seconds)
{
    int minutes = seconds < 0 ? 0 : (int)(seconds / 60);
    int hours = minutes / 60;
    int days = hours / 24;
    if (minutes < 1) {
        snprintf(out, size, "<1 min");
    } else if (hours < 1) {
        snprintf(out, size, "%d min", minutes);
    } else if (days < 1) {
        minutes % 60 ? snprintf(out, size, "%d h %d min", hours, minutes % 60) : snprintf(out, size, "%d h", hours);
    } else if (days < 14 && hours % 24 != 0) {
        snprintf(out, size, tr(T_DAYS_HOURS), days, hours % 24);
    } else {
        snprintf(out, size, tr(T_DAYS), days);
    }
    return out;
}

char *text_count(char *out, size_t size, int count)
{
    if (count < 1000) {
        snprintf(out, size, "%d", count);
    } else {
        snprintf(out, size, "%dk+", count < 10000 ? count / 1000 : 9);
    }
    return out;
}
