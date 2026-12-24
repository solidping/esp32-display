#pragma once

#include "store.h"

// Which incidents deserve an alert: those that opened since the previous board, and those that were reopened.
// Zeroed: nothing is known yet, the first board never rings.
typedef struct {
    bool known;
    int highest;  // number of the newest incident seen
    bool complete; // the previous list was not cut
    int count;    // of the previous list
    int numbers[LISTED_MAX];
} ring_t;

typedef struct {
    int count;
    bool reopened;              // all of them
    incident_t list[LISTED_MAX]; // newest first
} news_t;

// Fills news with the incidents to alert about, and remembers the board. Returns their count.
int ring_update(ring_t *ring, const board_t *board, news_t *news);

// Refreshes an alert on screen: incidents acknowledged or resolved since leave it. True when one of them was
// resolved, which is then in *resolved.
bool ring_refresh(news_t *news, const board_t *board, incident_t *resolved);
