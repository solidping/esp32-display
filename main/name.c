#include "name.h"

#include <stdint.h>
#include <stdio.h>

#include "esp_mac.h"
#include "plat.h"
#include "sdkconfig.h"

#define PREFIX "solidping-display-" CONFIG_DISPLAY_BOARD_ID "-"

static char s_name[] = PREFIX "xxxx";

// esp_netif refuses a longer name: a board needs an id of 9 characters at most.
_Static_assert(sizeof(s_name) - 1 <= 32, "DISPLAY_BOARD_ID is too long for a name on the network");

void name_init(void)
{
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_EFUSE_FACTORY));
    snprintf(s_name, sizeof(s_name), PREFIX "%02x%02x", mac[4], mac[5]);
}

const char *plat_name(void)
{
    return s_name;
}
