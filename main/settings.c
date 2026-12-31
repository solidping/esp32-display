#include "settings.h"

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "plat.h"
#include "sdkconfig.h"

static const char *TAG = "settings";

settings_t settings;
static nvs_handle_t s_nvs;

// A blob saved by an older firmware is shorter: the new fields stay as they are. By a newer one, longer: its end is left out.
void settings_load(const char *key, void *out, size_t size)
{
    size_t saved = 0;
    if (nvs_get_blob(s_nvs, key, NULL, &saved) != ESP_OK) {
        return;
    }
    void *blob = malloc(saved);
    assert(blob != NULL);
    if (nvs_get_blob(s_nvs, key, blob, &saved) == ESP_OK) {
        memcpy(out, blob, saved < size ? saved : size);
    }
    free(blob);
}

void settings_store(const char *key, const void *value, size_t size)
{
    esp_err_t err = nvs_set_blob(s_nvs, key, value, size);
    if (err == ESP_OK) {
        err = nvs_commit(s_nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s not saved: %s", key, esp_err_to_name(err));
    }
}

void settings_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(nvs_open("display", NVS_READWRITE, &s_nvs));
    strlcpy(settings.server, CONFIG_DISPLAY_DEFAULT_SERVER, sizeof(settings.server));
    settings_load("settings", &settings, sizeof(settings));
}

void settings_save(void)
{
    // One blob, so that a power cut never leaves a new network with an old password.
    settings_store("settings", &settings, sizeof(settings));
}

void settings_load_prefs(prefs_t *out)
{
    *out = (prefs_t)PREFS_DEFAULT;
    settings_load("prefs", out, sizeof(*out));
}

void plat_save_prefs(const prefs_t *prefs)
{
    settings_store("prefs", prefs, sizeof(*prefs));
}

void settings_erase(void)
{
    ESP_ERROR_CHECK(nvs_erase_all(s_nvs));
    ESP_ERROR_CHECK(nvs_commit(s_nvs));
}
