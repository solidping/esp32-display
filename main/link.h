#pragma once

// Keeps the state equal to what the server knows, over a permanent websocket. Works on its own as soon as the
// display is online and signed in.
void link_init(void);

// Forgets everything about the server, on sign-in and sign-out. The caller holds the lock of the state.
void link_reset(void);
