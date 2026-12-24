#include "ring.h"

#include <string.h>

static bool was_listed(const ring_t *ring, int number)
{
    for (int i = 0; i < ring->count; i++) {
        if (ring->numbers[i] == number) {
            return true;
        }
    }
    return false;
}

int ring_update(ring_t *ring, const board_t *board, news_t *news)
{
    news->count = 0;
    news->reopened = true;
    int highest = ring->highest;
    for (int i = 0; i < board->incidents_count; i++) {
        const incident_t *incident = &board->incidents[i];
        if (incident->number > highest) {
            highest = incident->number;
        }
        bool opened = incident->number > ring->highest;
        bool reopened = !opened && ring->complete && !was_listed(ring, incident->number);
        if (!ring->known || (!opened && !reopened) || incident->acknowledged != 0) {
            continue;
        }
        news->reopened = news->reopened && reopened;
        int at = news->count++;
        while (at > 0 && news->list[at - 1].number < incident->number) {
            news->list[at] = news->list[at - 1];
            at--;
        }
        news->list[at] = *incident;
    }
    ring->known = true;
    ring->highest = highest;
    ring->complete = board->incidents_total <= board->incidents_count;
    ring->count = board->incidents_count;
    for (int i = 0; i < board->incidents_count; i++) {
        ring->numbers[i] = board->incidents[i].number;
    }
    return news->count;
}

bool ring_refresh(news_t *news, const board_t *board, incident_t *resolved)
{
    bool any = false;
    int kept = 0;
    for (int i = 0; i < news->count; i++) {
        const incident_t *now = NULL;
        for (int j = 0; j < board->incidents_count && now == NULL; j++) {
            if (strcmp(board->incidents[j].uid, news->list[i].uid) == 0) {
                now = &board->incidents[j];
            }
        }
        if (now == NULL && board->incidents_total <= board->incidents_count) {
            *resolved = news->list[i];
            any = true;
        } else if (now == NULL) {
            news->list[kept++] = news->list[i]; // beyond the end of the list
        } else if (now->acknowledged == 0) {
            news->list[kept++] = *now;
        }
    }
    news->count = kept;
    return any;
}
