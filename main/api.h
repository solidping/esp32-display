#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_http_client.h"

// A connection to an HTTP server, kept open from one request to the next. Start with a zeroed one.
typedef struct {
    esp_http_client_handle_t client;
    int status;  // of the last answer
    char *body;  // of the last answer, always ends with a zero
    size_t size; // of the memory behind body
    size_t length;
} api_t;

// Returns whether the server answered, whatever the answer. Without a token, follows redirects. Without a body,
// it is a GET. Sets the clock from the answer.
bool api_request(api_t *api, const char *url, const char *token, const char *body);

// A POST of anything. Follows no redirect. On a new api_t, it is sent once.
bool api_post(api_t *api, const char *url, const char *token, const char *type, const void *body, size_t length);

// Where the last answer came from, after the redirects.
bool api_origin(api_t *api, char *out, size_t size);

void api_close(api_t *api);
