#include "url.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

bool url_split(const char *text, url_t *out)
{
    memset(out, 0, sizeof(*out));
    const char *separator = strstr(text, "://");
    if (separator == NULL || separator == text || separator - text >= (int)sizeof(out->scheme)) {
        return false;
    }
    for (const char *c = text; c < separator; c++) {
        out->scheme[c - text] = (char)tolower((unsigned char)*c);
    }
    const char *start = separator + 3;
    const char *end = start + strcspn(start, "/?#");
    out->path = end;
    for (const char *c = start; c < end; c++) {
        if (*c == '@') {
            start = c + 1; // after "user:password@"
        }
    }
    const char *colon = memchr(start, ':', end - start);
    if (colon != NULL) {
        char *port_end;
        long port = strtol(colon + 1, &port_end, 10);
        if (port_end != end || (colon + 1 < end && (port < 1 || port > 65535))) {
            return false; // an IPv6 address too
        }
        out->port = (int)port;
        end = colon;
    }
    if (end - start >= (int)sizeof(out->host)) {
        return false;
    }
    memcpy(out->host, start, end - start);
    return true;
}
