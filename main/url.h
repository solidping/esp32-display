#pragma once

#include <stdbool.h>

typedef struct {
    char scheme[8]; // lower case
    char host[254]; // without the port
    int port;       // 0: none in the URL
    const char *path; // the rest of the text, from the "/" or "?" after the host. May be empty.
} url_t;

bool url_split(const char *text, url_t *out);
