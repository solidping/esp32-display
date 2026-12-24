#pragma once

#include <stdbool.h>

// Shows the screen and takes touches over HTTP, for whoever has the code: http://<address of the display>.
void remote_tick(void); // to call a few times per second: starts, stops, counts the viewers

// What to know first when something is wrong, as JSON. To free with cJSON_free.
char *remote_status(void);

void remote_set(bool on); // the switch, without the lock of the state
