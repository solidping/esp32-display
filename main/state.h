#pragma once

#include "store.h"

// What the interface shows. Read and written under the lock, which the interface holds while it draws.
extern store_t state;

void state_init(void);
void state_lock(void);
void state_unlock(void);
void state_show(void); // releases the lock, and has the interface draw what changed
