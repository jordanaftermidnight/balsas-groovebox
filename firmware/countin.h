// SPDX-License-Identifier: GPL-3.0-or-later
// The count-in before a recording: one or two bars of four beats, clicked, then the sequencer starts at step 1. Counts the
// sequencer's own ticks (96 a beat), so it follows the tempo and the MIDI clock as the pattern does. No hardware, no libc.
#ifndef COUNTIN_H
#define COUNTIN_H
#include <stdint.h>

#define CI_TICKS_BEAT 96u
#define CI_BEATS_BAR 4u
#define CI_MAX_BARS 2

typedef struct {
    uint16_t total, left;                         // ticks of the whole count, and still to come
    uint8_t on;
} countin_t;

static void ci_begin(countin_t *c, int bars) {
    c->on = 0;
    if (bars < 1)
        return;
    if (bars > CI_MAX_BARS)
        bars = CI_MAX_BARS;
    c->total = c->left = (uint16_t)((uint32_t)bars * CI_BEATS_BAR * CI_TICKS_BEAT);
    c->on = 1;
}

static void ci_cancel(countin_t *c) { c->on = 0; }

// One sequencer tick. *click: 0 nothing, 1 a beat, 2 the first beat of a bar. 1 = the count has just ended.
static int ci_tick(countin_t *c, int *click) {
    const uint32_t at = (uint32_t)(c->total - c->left);
    *click = 0;
    if (!c->on)
        return 0;
    if (at % CI_TICKS_BEAT == 0)
        *click = at % (CI_BEATS_BAR * CI_TICKS_BEAT) == 0 ? 2 : 1;
    if (--c->left == 0) {
        c->on = 0;
        return 1;
    }
    return 0;
}

// The beats still to count, the one now sounding included: 8 4 .. 1 for two bars. 0 when off.
static int ci_beats_left(const countin_t *c) {
    return c->on ? (int)((c->left + CI_TICKS_BEAT - 1u) / CI_TICKS_BEAT) : 0;
}
#endif
