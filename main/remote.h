#pragma once

// Test builds only (CONFIG_DISPLAY_REMOTE): shows the screen and takes touches over HTTP, for scripts/remote.py.
// There is no authentication: whoever is on the network can use it.
void remote_init(void);
