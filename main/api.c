#include "api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "store.h"
#include "url.h"

#define TIMEOUT_MS 10000
#define BODY_MAX (1024 * 1024)

static const char *TAG = "api";

static void set_clock(const char *date)
{
    struct tm utc = {0};
    if (strptime(date, "%a, %d %b %Y %H:%M:%S", &utc) == NULL) {
        return;
    }
    time_t now = mktime(&utc); // the display has no time zone: local time is UTC
    if (llabs((long long)now - time(NULL)) > 2) {
        struct timeval value = {.tv_sec = now};
        settimeofday(&value, NULL);
        ESP_LOGI(TAG, "clock set to %s", date);
    }
}

static bool append(api_t *api, const char *data, size_t length)
{
    size_t needed = api->length + length + 1;
    if (needed > api->size) {
#ifdef CONFIG_SPIRAM
        size_t size = needed * 2;
#else
        size_t size = needed + 1024; // for a moment there are two of them
#endif
        char *grown = needed > BODY_MAX ? NULL : heap_caps_realloc(api->body, size, BIG_CAPS);
        if (grown == NULL) {
            return false;
        }
        api->body = grown;
        api->size = size;
    }
    memcpy(api->body + api->length, data, length);
    api->length += length;
    api->body[api->length] = '\0';
    return true;
}

static esp_err_t on_event(esp_http_client_event_t *event)
{
    api_t *api = event->user_data;
    if (event->event_id == HTTP_EVENT_ON_HEADER && strcasecmp(event->header_key, "Date") == 0) {
        set_clock(event->header_value);
    } else if (event->event_id == HTTP_EVENT_ON_HEADERS_COMPLETE) {
        api->length = 0; // a redirect starts a new answer
    } else if (event->event_id == HTTP_EVENT_ON_DATA && !append(api, event->data, event->data_len)) {
        ESP_LOGE(TAG, "answer too long");
        return ESP_FAIL;
    }
    return ESP_OK;
}

static bool open_client(api_t *api, const char *url, bool follow)
{
    esp_http_client_config_t config = {
        .url = url,
        .event_handler = on_event,
        .user_data = api,
        .timeout_ms = TIMEOUT_MS,
        .disable_auto_redirect = !follow,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
        .user_agent = "solidping-display",
    };
    api->client = esp_http_client_init(&config);
    return api->client != NULL;
}

typedef struct {
    const char *type; // of the body
    const char *data; // NULL: a GET
    size_t length;
    bool follow; // redirects
} body_t;

static bool perform(api_t *api, const char *url, const char *token, const body_t *body)
{
    if (api->client == NULL && !open_client(api, url, body->follow)) {
        return false;
    }
    api->length = 0;
    append(api, "", 0);
    esp_http_client_set_url(api->client, url);
    esp_http_client_set_method(api->client, body->data != NULL ? HTTP_METHOD_POST : HTTP_METHOD_GET);
    esp_http_client_set_post_field(api->client, body->data, body->length);
    if (body->data != NULL) {
        esp_http_client_set_header(api->client, "Content-Type", body->type);
    }
    if (token != NULL) {
        char header[256];
        snprintf(header, sizeof(header), "Bearer %s", token);
        esp_http_client_set_header(api->client, "Authorization", header);
    }
    esp_err_t err = esp_http_client_perform(api->client);
    api->status = esp_http_client_get_status_code(api->client);
    // A 401 is an answer like another: esp_http_client reports an error because it cannot log in.
    if (err == ESP_OK || api->status == 401) {
        return true;
    }
    ESP_LOGW(TAG, "%s", esp_err_to_name(err));
    return false;
}

static bool request(api_t *api, const char *url, const char *token, const body_t *body)
{
    bool reused = api->client != NULL;
    if (perform(api, url, token, body)) {
        return true;
    }
    api_close(api);
    // The server closes the connections that did not serve for a while: that is not an outage.
    if (reused && perform(api, url, token, body)) {
        return true;
    }
    api_close(api);
    return false;
}

bool api_request(api_t *api, const char *url, const char *token, const char *body)
{
    // The token is for one server: a redirect must not take it to another.
    body_t json = {"application/json", body, body != NULL ? strlen(body) : 0, token == NULL};
    return request(api, url, token, &json);
}

bool api_post(api_t *api, const char *url, const char *token, const char *type, const void *body, size_t length)
{
    // Never followed: a redirect would turn it into a GET.
    body_t other = {type, body, length, false};
    return request(api, url, token, &other);
}

bool api_origin(api_t *api, char *out, size_t size)
{
    char full[512];
    url_t url;
    if (esp_http_client_get_url(api->client, full, sizeof(full)) != ESP_OK || !url_split(full, &url)) {
        return false;
    }
    bool usual = url.port == 0 || url.port == (strcmp(url.scheme, "https") == 0 ? 443 : 80);
    int length = usual ? snprintf(out, size, "%s://%s", url.scheme, url.host)
                       : snprintf(out, size, "%s://%s:%d", url.scheme, url.host, url.port);
    return (size_t)length < size;
}

void api_close(api_t *api)
{
    if (api->client != NULL) {
        esp_http_client_cleanup(api->client);
    }
    heap_caps_free(api->body);
    int status = api->status;
    *api = (api_t){.status = status};
}
