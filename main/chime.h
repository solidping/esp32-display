// The SolidPing sounds, computed while they play: no audio file in flash.
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef enum { CHIME_SIGNATURE, CHIME_DOWN, CHIME_DEGRADED, CHIME_LOST } chime_t; // the order of SCORES

#define CHIME_RATE 16000 // Hz
#define CHIME_PARTIALS 20 // the five notes of the signature

// One decaying sine: y[n] = a * y[n-1] - b * y[n-2]. Two multiplications per sample, no table.
typedef struct {
    int32_t a, b;   // Q29
    int32_t y1, y2; // Q15 sample, 8 bits of headroom below
} chime_partial_t;

typedef struct {
    const uint8_t *next; // the next note of the score
    uint32_t now;        // samples since the start
    uint8_t slot;        // the oldest partial, replaced first
    chime_partial_t partial[CHIME_PARTIALS];
} chime_state_t;

void chime_start(chime_state_t *state, chime_t sound);

// Writes `count` mono samples. False once the sound is over: the rest is silence.
bool chime_render(chime_state_t *state, int16_t *out, int count);
