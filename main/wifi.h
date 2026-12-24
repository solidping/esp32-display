#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "store.h"

typedef enum {
    WIFI_JOINED,
    WIFI_WRONG_PASSWORD,
    WIFI_NOT_FOUND,
    WIFI_NO_ADDRESS, // joined, but no answer from DHCP
    WIFI_FAILED,
} wifi_result_t;

void wifi_init(void);

// Networks in range, strongest first, one entry per name. Returns how many were written. When the
// display is offline, this also stops wifi_join_forever. Never call it during wifi_join.
size_t wifi_scan(network_t *out, size_t max);

// Joins a network and waits for the result. Once joined, the display reconnects by itself.
wifi_result_t wifi_join(const char *ssid, const char *password);

// Ends the wifi_join under way in another task, which returns WIFI_FAILED.
void wifi_join_cancel(void);

// Joins a known network in the background and keeps trying.
void wifi_join_forever(const char *ssid, const char *password);

// Joined, with an address. Fills what it is connected with.
bool wifi_is_online(int8_t *rssi, char address[16]);
