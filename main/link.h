#pragma once

#include <stddef.h>

// Keeps the state equal to what the server knows, over a permanent websocket. Works on its own as soon as the
// display is online and signed in.
void link_init(void);

// Forgets everything about the server, on sign-in and sign-out. The caller holds the lock of the state.
void link_reset(void);

// The slug of the organization, empty until the server said it. The caller holds the lock of the state.
void link_org(char *out, size_t size);
