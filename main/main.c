#include <stdio.h>
#include <string.h>
#include <time.h>

#include "console.h"
#include "esp_app_desc.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "health.h"
#include "link.h"
#include "log.h"
#include "name.h"
#include "plat.h"
#include "portal.h"
#include "remote.h"
#include "report.h"
#include "screen.h"
#include "sdkconfig.h"
#include "settings.h"
#include "setup.h"
#include "state.h"
#include "update.h"
#include "wifi.h"

#define TICK_MS 200

static const char *TAG = "display";

int64_t plat_uptime_ms(void)
{
    return esp_timer_get_time() / 1000;
}

int64_t plat_time(void)
{
    return time(NULL); // set from the answers of the server
}

const char *plat_version(void)
{
#ifdef CONFIG_DISPLAY_REMOTE
    static char version[40];
    snprintf(version, sizeof(version), "%s-test", esp_app_get_description()->version);
    return version;
#else
    return esp_app_get_description()->version;
#endif
}

int plat_free_memory(void)
{
    return (int)heap_caps_get_free_size(MALLOC_CAP_8BIT);
}

static void load_state(void)
{
    strcpy(state.ssid, settings.ssid);
    strcpy(state.server, settings.server);
    strcpy(state.org_name, settings.org_name);
    state.signed_in = settings.token[0] != '\0';
}

static void watch_network(void)
{
    int8_t rssi = 0;
    char address[16] = "";
    bool online = wifi_is_online(&rssi, address);
    state_lock();
    bool changed = online != state.online || strcmp(address, state.address) != 0;
    state.online = online;
    state.rssi = rssi;
    strcpy(state.address, address);
    state.version += changed;
    state_unlock();
    if (changed) {
        ESP_LOGI(TAG, "%s%s", online ? "online, address " : "offline", address);
    }
}

void app_main(void)
{
    log_init();
    state_init();
    settings_init();
    health_init();
    prefs_t prefs;
    settings_load_prefs(&prefs);
    load_state();
    ESP_LOGI(TAG, "version %s", plat_version());

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    name_init();
    ESP_LOGI(TAG, "name %s", plat_name());
    wifi_init();
    if (settings.ssid[0] != '\0') {
        wifi_join_forever(settings.ssid, settings.password);
    }
    setup_init();
    report_init(); // before the link, which tells it that the server answers
    link_init();
    screen_init(&prefs); // after what the interface asks things from
    update_init();
    console_init();
#ifdef CONFIG_DISPLAY_REMOTE
    remote_init();
#endif

#ifdef CONFIG_DISPLAY_SMALL
    if (settings.ssid[0] == '\0') {
        portal_open();
    }
#endif

    while (true) {
        watch_network();
        vTaskDelay(pdMS_TO_TICKS(TICK_MS));
    }
}
