#pragma once

// How this display does, sent to CONFIG_DISPLAY_HEALTH_URL a few minutes after the start, then every 4 hours. Only when
// its owner chose so in the settings. It names the display by a random number, and says nothing about its network, its
// server or its checks: what it says is in README.md. Not to be confused with a report of a problem (report.h).

// Counts the crashes of this version. Call it after settings_init.
void health_init(void);

// Sends the report when it is time. For the task of the updates only: TLS runs on it, and a new firmware says nothing
// before it is kept.
void health_tick(void);
