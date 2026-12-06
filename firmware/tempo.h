// SPDX-License-Identifier: GPL-3.0-or-later
// The instrument's tempo: MIDI clock (24 a beat) when it arrives, from one input at a time, else the knob. The last
// clocked tempo stays when the clock stops, until the knob is turned. Times are microseconds and may wrap. No
// hardware access, no C library.
#ifndef TEMPO_H
#define TEMPO_H
#include <stdint.h>
#include "fx.h"                                  // FX_TIMES, BPM_*

#define TEMPO_WINDOW 97                          // clocks measured over: 4 beats and their ends
#define TEMPO_USE 25                             // enough to trust: a beat
#define TEMPO_QUIET_US 500000u                   // no clock this long: it has stopped
#define TEMPO_BURST_US 4000u                     // closer than any real clock: delivered late, together

typedef struct {
    uint32_t at[TEMPO_WINDOW], last;
    uint8_t count, head;                         // entries held, and where the next goes
    uint8_t source;                              // which input leads (1 USB, 2 TRS), 0 none yet
    uint32_t clocks;                             // every clock of the leading input, counted whatever the window does
    uint8_t held;                                // started again: the tempo stays until the window is full
    uint8_t manual;                              // the knob's tempo: the one that is saved
    float bpm;                                   // the tempo in use
} tempo_t;

static void tempo_init(tempo_t *t, int bpm) {
    t->count = t->head = t->source = t->held = 0;
    t->last = 0;
    t->clocks = 0;
    t->manual = (uint8_t)bpm;
    t->bpm = (float)bpm;
}

static int tempo_external(const tempo_t *t, uint32_t now_us) {
    return t->source && now_us - t->last < TEMPO_QUIET_US;
}

// Call often. A clock that has stopped is let go of: its tempo stays in use, and the next set or knob replaces it.
static void tempo_idle(tempo_t *t, uint32_t now_us) {
    if (t->source && now_us - t->last >= TEMPO_QUIET_US)
        t->source = t->count = t->held = 0;
}

// a saved tempo was loaded; a running clock still leads
static void tempo_set(tempo_t *t, int bpm) {
    t->manual = (uint8_t)(bpm < BPM_MIN ? BPM_MIN : bpm > BPM_MAX ? BPM_MAX : bpm);
    if (!t->source)
        t->bpm = (float)t->manual;
}

static void tempo_knob(tempo_t *t, int detents, uint32_t now_us) {
    int v;
    if (tempo_external(t, now_us))
        return;
    t->source = 0;
    t->count = 0;
    v = (int)(t->bpm + 0.5f) + detents;
    t->manual = (uint8_t)(v < BPM_MIN ? BPM_MIN : v > BPM_MAX ? BPM_MAX : v);
    t->bpm = (float)t->manual;
}

// the oldest and the newest entry's distance in time
static uint32_t tempo_span(const tempo_t *t) {
    const uint32_t newest = t->at[(t->head + TEMPO_WINDOW - 1u) % TEMPO_WINDOW];
    return newest - t->at[(t->head + TEMPO_WINDOW - t->count) % TEMPO_WINDOW];
}

// The time of one clock: the middle of the newest quarter of the window against the middle of the oldest, so that
// single clocks read late or early (the inputs are read once a 3 ms block) hardly move the result.
static float tempo_period(const tempo_t *t) {
    const int g = t->count / 4;
    const uint32_t from = (t->head + TEMPO_WINDOW - t->count) % TEMPO_WINDOW;
    const uint32_t zero = t->at[from];
    float old = 0.f, young = 0.f;
    int i;
    for (i = 0; i < g; i++) {
        old += (float)(t->at[(from + (uint32_t)i) % TEMPO_WINDOW] - zero);
        young += (float)(t->at[(from + (uint32_t)(t->count - g + i)) % TEMPO_WINDOW] - zero);
    }
    return (young - old) / (float)(g * (t->count - g));
}

static void tempo_clock(tempo_t *t, uint32_t now_us, int source) {
    const uint32_t gap = now_us - t->last;
    int odd;
    if (t->source != source) {
        if (t->source && gap < TEMPO_QUIET_US)   // the other input leads
            return;
        t->source = (uint8_t)source;
        t->count = t->held = 0;                  // a new clock: follow it as soon as there is a beat of it
        t->last = now_us;
        t->clocks++;
        return;
    }
    t->last = now_us;
    t->clocks++;
    // a tick lost or extra, a bunch (a muted moment) or a big change of tempo: start the window again, without this
    // clock, and hold the tempo until the window is whole
    odd = gap < TEMPO_BURST_US || gap > TEMPO_QUIET_US;
    if (!odd && t->count >= 4) {
        // a tick lost: half as long again as usual. An extra one: two ticks within one and a half periods (single
        // gaps are too coarse at fast tempos to tell, read as they are in 3 ms steps)
        const uint32_t usual = tempo_span(t) / (t->count - 1u);
        const uint32_t two = now_us - t->at[(t->head + TEMPO_WINDOW - 2u) % TEMPO_WINDOW];
        odd = 2u * gap > 3u * usual || 2u * two < 3u * usual;
    }
    if (odd) {
        t->count = 0;
        t->held = 1;
        return;
    }
    t->at[t->head] = now_us;
    t->head = (uint8_t)((t->head + 1u) % TEMPO_WINDOW);
    if (t->count < TEMPO_WINDOW)
        t->count++;
    if (t->count >= TEMPO_USE) {
        const float bpm = 2500000.0f / tempo_period(t);                             // 60 s / 24
        const float off = bpm > t->bpm ? bpm - t->bpm : t->bpm - bpm;
        // while the window grows, each estimate is better than the last; once full, only a real change counts
        if (bpm >= 20.f && bpm <= 300.f
            && ((!t->held && t->count < TEMPO_WINDOW) || (t->count == TEMPO_WINDOW && off > 0.004f * t->bpm)))
            t->bpm = bpm;
    }
}

static float tempo_bpm(const tempo_t *t) { return t->bpm; }

// FX_TIME: 1/32 1/16T 1/16 1/8T 1/16D 1/8 1/4T 1/8D 1/4 1/4D 1/2. At most 3 s: a longer one is halved until it fits;
// *playing says which value that makes it.
static float tempo_delay_seconds(float bpm, int division, int *playing) {
    static const float beats[FX_TIMES] = {0.125f, 1.f / 6.f, 0.25f, 1.f / 3.f, 0.375f, 0.5f, 2.f / 3.f, 0.75f, 1.f, 1.5f, 2.f};
    static const uint8_t half[FX_TIMES] = {0, 1, 0, 1, 4, 2, 3, 4, 5, 7, 8};
    int i = division < 0 ? 0 : division >= FX_TIMES ? FX_TIMES - 1 : division;
    if (!(bpm >= 20.f))
        bpm = 20.f;
    while (beats[i] * 60.f / bpm > 3.f && half[i] != i)
        i = half[i];
    *playing = i;
    return beats[i] * 60.f / bpm > 3.f ? 3.f : beats[i] * 60.f / bpm;
}

#endif
