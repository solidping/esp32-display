#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "store.h"

// The answers of the SolidPing API, in the terms of the store. False when an answer is not the expected JSON:
// what was there is then untouched.

bool parse_incidents(const char *json, board_t *board);
bool parse_failing(const char *json, board_t *board);
bool parse_others(const char *json, board_t *board);
bool parse_silent(const char *json, board_t *board);
bool parse_check(const char *json, check_details_t *details);

// How many items match a request, whatever the length of the page. -1 when unknown.
int parse_total(const char *json);

// Copies the text at a path such as "organization.slug". False when it is missing or too long.
bool parse_text(const char *json, const char *path, char *out, size_t size);

int64_t parse_time(const char *iso); // "2026-12-24T15:53:05.75Z". 0 when it is not a time.
