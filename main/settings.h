#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "store.h"

#define TOKEN_SIZE 200

// What survives a power cut. Read and written under the lock of the state.
typedef struct {
    char ssid[33]; // empty before the first setup
    char password[65];
    char server[201];
    char token[TOKEN_SIZE]; // empty: not signed in
    char org_name[80];
    bool manual_updates;
    uint8_t update_every_h; // 0: the default, every day. manual_updates turns them off.
    // New fields go at the end, and 0 must be their default: a display keeps the settings an older firmware saved.
} settings_t;

extern settings_t settings;

void settings_init(void); // loads them
void settings_save(void);
void settings_load_prefs(prefs_t *out);
void settings_erase(void);
