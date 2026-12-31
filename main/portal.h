#pragma once

// The setup of a display without touch (CONFIG_DISPLAY_SMALL): the display opens a Wi-Fi hotspot, and the phone that
// joins it gets the page portal.html. The interface follows state.hotspot.

// Opens it, or does nothing when it is open. It closes once the setup worked, or after 10 minutes without anyone when
// the display already has a network. Does not wait.
void portal_open(void);
