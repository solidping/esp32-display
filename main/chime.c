#include "chime.h"

#include <math.h>
#include <string.h>

#define STEP (CHIME_RATE * 15 / 100) // 150 ms, a quarter of a beat
#define Q29 536870912.0f
#define END 0xff
#define PARTIALS_PER_NOTE 4

// Notes: time in steps, MIDI number, level in percent. Then END and the length in steps.
// G5 D5 B flat 4: minor, it is down. G5 C6: not settled. A small speaker plays little below 500 Hz.
static const uint8_t DOWN[] = {0, 79, 85, 1, 74, 90, 2, 70, 100, END, 12};
static const uint8_t DEGRADED[] = {0, 79, 80, 2, 84, 85, END, 10};
static const uint8_t *const SCORES[] = {DOWN, DEGRADED};

// Frequency ratio, level, decay per second.
static const float MALLET[PARTIALS_PER_NOTE][3] = {{1, 0.62f, 4.2f}, {2, 0.14f, 9}, {3.93f, 0.16f, 22}, {0.5f, 0.12f, 5}};

static void strike(chime_state_t *state, const uint8_t *note)
{
    float hz = 440 * exp2f((note[1] - 69) / 12.0f);
    for (int i = 0; i < PARTIALS_PER_NOTE; i++) {
        const float *p = MALLET[i];
        float w = 2 * (float)M_PI * hz * p[0] / CHIME_RATE, r = expf(-p[2] / CHIME_RATE);
        chime_partial_t *partial = &state->partial[state->slot];
        partial->a = (int32_t)(2 * r * cosf(w) * (Q29 - 64));
        partial->b = (int32_t)(r * r * Q29);
        partial->y1 = 0; // starts at zero, rising: no click
        partial->y2 = (int32_t)(-sinf(w) * p[1] * note[2] / 100 * 0.6f * 32767 * 256);
        state->slot = (state->slot + 1) % CHIME_PARTIALS;
    }
}

void chime_start(chime_state_t *state, chime_t sound)
{
    memset(state, 0, sizeof(*state));
    state->next = SCORES[sound];
}

bool chime_render(chime_state_t *state, int16_t *out, int count)
{
    uint32_t end = UINT32_MAX;
    for (int n = 0; n < count; n++, state->now++) {
        while (state->next[0] != END && state->now >= state->next[0] * (uint32_t)STEP) {
            strike(state, state->next);
            state->next += 3;
        }
        if (state->next[0] == END) {
            end = state->next[1] * (uint32_t)STEP;
        }
        int32_t sum = 0;
        for (int i = 0; i < CHIME_PARTIALS; i++) {
            chime_partial_t *p = &state->partial[i];
            int32_t y = (int32_t)(((int64_t)p->a * p->y1 - (int64_t)p->b * p->y2) >> 29);
            p->y2 = p->y1;
            p->y1 = y;
            sum += y >> 8;
        }
        uint32_t left = state->now < end ? end - state->now : 0;
        if (left < STEP) { // fades out over the last step
            sum = (int32_t)((int64_t)sum * left / STEP);
        }
        out[n] = sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum;
    }
    return state->now < end;
}
