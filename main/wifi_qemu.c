// Replaces wifi.c in QEMU: Ethernet for the network, fixed answers for the radio.
#include "wifi.h"

#include <string.h>

#include "esp_eth.h"
#include "esp_eth_mac_openeth.h"
#include "esp_eth_netif_glue.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "plat.h"

static volatile bool s_online;

void wifi_init(void)
{
    esp_netif_config_t netif_config = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *netif = esp_netif_new(&netif_config);
    ESP_ERROR_CHECK(esp_netif_set_hostname(netif, plat_name()));
    eth_mac_config_t mac_config = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy_config = ETH_PHY_DEFAULT_CONFIG();
    phy_config.autonego_timeout_ms = 100;
    esp_eth_config_t config =
        ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mac_config), esp_eth_phy_new_generic(&phy_config));
    esp_eth_handle_t eth = NULL;
    ESP_ERROR_CHECK(esp_eth_driver_install(&config, &eth));
    ESP_ERROR_CHECK(esp_netif_attach(netif, esp_eth_new_netif_glue(eth)));
    ESP_ERROR_CHECK(esp_eth_start(eth));
}

size_t wifi_scan(network_t *out, size_t max)
{
    static const network_t networks[] = {
        {"acme-office", -48, true, true},
        {"acme-guest", -61, false, true},
        {"acme-corp", -70, true, false},
    };
    size_t count = sizeof(networks) / sizeof(networks[0]);
    count = count < max ? count : max;
    memcpy(out, networks, count * sizeof(networks[0]));
    return count;
}

wifi_result_t wifi_join(const char *ssid, const char *password)
{
    vTaskDelay(pdMS_TO_TICKS(1000));
    s_online = strcmp(ssid, "acme-guest") == 0 ||
               (strcmp(ssid, "acme-office") == 0 && strcmp(password, "correct horse") == 0);
    return s_online ? WIFI_JOINED : strcmp(ssid, "acme-office") == 0 ? WIFI_WRONG_PASSWORD : WIFI_NOT_FOUND;
}

void wifi_join_cancel(void)
{
}

void wifi_join_forever(const char *ssid, const char *password)
{
    wifi_join(ssid, password);
}

void wifi_hotspot_start(const char *ssid)
{
}

void wifi_hotspot_stop(void)
{
}

bool wifi_is_online(int8_t *rssi, char address[16])
{
    if (s_online) {
        *rssi = -48;
        strcpy(address, "10.0.2.15");
    }
    return s_online;
}
