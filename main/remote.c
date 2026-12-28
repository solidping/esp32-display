#include "remote.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "log.h"
#include "png.h"
#include "screen.h"
#include "status.h"
#include "store.h"

// The requests are served one at a time, by one task: no lock.
static BIG uint16_t s_pixels[SCREEN_PIXELS];

static esp_err_t answer(httpd_req_t *request, const char *status, const char *text)
{
    httpd_resp_set_status(request, status);
    httpd_resp_set_type(request, "text/plain");
    httpd_resp_sendstr(request, text);
    return ESP_OK;
}

// Not a secret. A web page cannot send this header to another site, so none can touch the display through the browser
// of someone on the network.
static bool is_allowed(httpd_req_t *request)
{
    if (httpd_req_get_hdr_value_len(request, "X-Display") > 0) {
        return true;
    }
    answer(request, "403 Forbidden", "Use scripts/remote.py.");
    return false;
}

static int get_number(httpd_req_t *request, const char *name, int otherwise)
{
    char query[64];
    char value[16];
    if (httpd_req_get_url_query_str(request, query, sizeof(query)) != ESP_OK ||
        httpd_query_key_value(query, name, value, sizeof(value)) != ESP_OK) {
        return otherwise;
    }
    return (int)strtol(value, NULL, 10);
}

typedef struct {
    httpd_req_t *request;
    size_t length;
    char data[4096];
} pieces_t;

static void send_piece(void *user, const void *data, size_t size)
{
    pieces_t *pieces = user;
    while (size > 0) {
        size_t part = sizeof(pieces->data) - pieces->length;
        part = part < size ? part : size;
        memcpy(pieces->data + pieces->length, data, part);
        pieces->length += part;
        data = (const char *)data + part;
        size -= part;
        if (pieces->length == sizeof(pieces->data)) {
            httpd_resp_send_chunk(pieces->request, pieces->data, pieces->length);
            pieces->length = 0;
        }
    }
}

static esp_err_t send_png(httpd_req_t *request)
{
    static BIG pieces_t pieces;
    if (!is_allowed(request)) {
        return ESP_OK;
    }
    screen_copy(s_pixels);
    httpd_resp_set_type(request, "image/png");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    pieces.request = request;
    pieces.length = 0;
    png_encode(s_pixels, SCREEN_WIDTH, SCREEN_HEIGHT, send_piece, &pieces);
    if (pieces.length > 0) {
        httpd_resp_send_chunk(request, pieces.data, pieces.length);
    }
    return httpd_resp_send_chunk(request, NULL, 0);
}

static esp_err_t take_touch(httpd_req_t *request)
{
    if (!is_allowed(request)) {
        return ESP_OK;
    }
    int x = get_number(request, "x", -1);
    int y = get_number(request, "y", -1);
    if (x < 0 || x >= SCREEN_WIDTH || y < 0 || y >= SCREEN_HEIGHT) {
        return answer(request, "400 Bad Request", "x is 0 to 319, y is 0 to 239.");
    }
    screen_touch(x, y, get_number(request, "down", 0) != 0);
    return answer(request, "204 No Content", "");
}

static esp_err_t take_report(httpd_req_t *request)
{
    if (!is_allowed(request)) {
        return ESP_OK;
    }
    screen_report();
    return answer(request, "204 No Content", "");
}

static esp_err_t send_status(httpd_req_t *request)
{
    if (!is_allowed(request)) {
        return ESP_OK;
    }
    char *text = status_json();
    httpd_resp_set_type(request, "application/json");
    esp_err_t err = httpd_resp_sendstr(request, text != NULL ? text : "{}");
    cJSON_free(text);
    return err;
}

static esp_err_t send_log(httpd_req_t *request)
{
    static BIG char text[LOG_SIZE + 1];
    if (!is_allowed(request)) {
        return ESP_OK;
    }
    httpd_resp_set_type(request, "text/plain; charset=utf-8");
    return httpd_resp_send(request, text, log_copy(text, sizeof(text)));
}

void remote_init(void)
{
    static const httpd_uri_t handlers[] = {
        {.uri = "/screen.png", .method = HTTP_GET, .handler = send_png},
        {.uri = "/touch", .method = HTTP_POST, .handler = take_touch},
        {.uri = "/report", .method = HTTP_POST, .handler = take_report},
        {.uri = "/status", .method = HTTP_GET, .handler = send_status},
        {.uri = "/log", .method = HTTP_GET, .handler = send_log},
    };
    httpd_handle_t server;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    ESP_ERROR_CHECK(httpd_start(&server, &config));
    for (size_t i = 0; i < sizeof(handlers) / sizeof(handlers[0]); i++) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &handlers[i]));
    }
    ESP_LOGW("remote", "test build: anyone on the network can see and touch this display");
}
