// SPDX-License-Identifier: GPL-3.0-or-later
// One part's arpeggiator (design: docs/superpowers/specs/2026-12-06-arpeggiator-chords-design.md). Held notes in; each
// tick of a clock the caller owns, notes on and off out. The pool is the held notes (a chord expanded on each) over the
// octave range, ordered by the mode. No hardware access, no C library.
#ifndef ARP_H
#define ARP_H
#include <stdint.h>
#include "chord.h"

enum { AM_OFF, AM_UP, AM_DOWN, AM_UPDN, AM_RAND, AM_ORDER };
enum { AL_QUARTER, AL_EIGHTH, AL_EIGHTH_T, AL_SIXTEENTH, AL_SIXTEENTH_T, AL_THIRTYSECOND, AL_COUNT };
#define ARP_HELD 8
#define ARP_POOL (ARP_HELD * 4 * 4)                // 8 notes of 4 chord notes over 4 octaves

typedef struct { uint8_t mode, rate, octaves, gate, swing, prob, random, latch, chord; } arp_set_t;
typedef struct { uint8_t on, note, velocity; } arp_event_t;

typedef struct arp_t {
    arp_set_t set;
    uint8_t held[ARP_HELD], nheld;                 // in the order they were pressed
    uint8_t down;                                  // keys down now (a latched group is not down)
    uint8_t lastvel, restart, base_rate, realign;
    uint16_t age;                                  // ticks since the last step began
    int16_t sounding;                              // the note on, -1 none
    uint16_t left;                                 // ticks until it ends
    uint32_t seed, base, step;                     // the step counter and the tick the steps are counted from
} arp_t;

static const uint8_t ARP_TICKS[AL_COUNT] = {96, 48, 32, 24, 16, 12};

static void arp_set_defaults(arp_set_t *s) {
    s->mode = AM_OFF;
    s->rate = AL_SIXTEENTH;
    s->octaves = 1;
    s->gate = 60;
    s->swing = 50;
    s->prob = 100;
    s->random = 0;
    s->latch = 0;
    s->chord = CH_OFF;
}
static uint8_t arp_c(int v, int lo, int hi) { return (uint8_t)(v < lo ? lo : v > hi ? hi : v); }
static void arp_set_clamp(arp_set_t *s) {
    s->mode = arp_c(s->mode, 0, AM_ORDER);
    s->rate = arp_c(s->rate, 0, AL_COUNT - 1);
    s->octaves = arp_c(s->octaves, 1, 4);
    s->gate = arp_c(s->gate, 5, 100);
    s->swing = arp_c(s->swing, 50, 75);
    s->prob = arp_c(s->prob, 0, 100);
    s->random = arp_c(s->random, 0, 100);
    s->latch = arp_c(s->latch, 0, 1);
    s->chord = arp_c(s->chord, 0, CH_COUNT - 1);
}

// the settings by number, as the page's knobs reach them
enum { ARP_MODE, ARP_RATE, ARP_OCTAVES, ARP_GATE, ARP_SWING, ARP_PROB, ARP_RANDOM, ARP_LATCH, ARP_CHORD, ARP_SETTINGS };

// A knob turned by `detents`: gate, probability and randomise go by 5, the rest by 1. 1 = the setting changed.
static int arp_turn(arp_set_t *s, int id, int detents) {
    uint8_t *f, was;
    int lo = 0, hi = 1, by = 1;
    if (id < 0 || id >= ARP_SETTINGS)
        return 0;
    f = &s->mode + id;
    switch (id) {
    case ARP_MODE: hi = AM_ORDER; break;
    case ARP_RATE: hi = AL_COUNT - 1; break;
    case ARP_OCTAVES: lo = 1; hi = 4; break;
    case ARP_GATE: lo = 5; hi = 100; by = 5; break;
    case ARP_SWING: lo = 50; hi = 75; break;
    case ARP_PROB:
    case ARP_RANDOM: hi = 100; by = 5; break;
    case ARP_CHORD: hi = CH_COUNT - 1; break;
    default: break;
    }
    was = *f;
    *f = arp_c((int)*f + detents * by, lo, hi);
    return *f != was;
}
static const char *arp_mode_name(int m) {
    static const char *const name[6] = {"OFF", "UP", "DOWN", "UPDN", "RAND", "ORDER"};
    return name[m < 0 || m > AM_ORDER ? 0 : m];
}
static const char *arp_rate_name(int r) {
    static const char *const name[AL_COUNT] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
    return name[r < 0 || r >= AL_COUNT ? AL_SIXTEENTH : r];
}

static void arp_init(arp_t *a, uint32_t seed) {
    uint8_t *p = (uint8_t *)a;
    uint32_t i;
    for (i = 0; i < sizeof *a; i++)
        p[i] = 0;
    arp_set_defaults(&a->set);
    a->seed = seed ? seed : 1u;
    a->sounding = -1;
    a->restart = 1;
    a->base_rate = AL_SIXTEENTH;
}

static uint32_t arp_rand(arp_t *a) {
    if (!a->seed)                                  // never seeded (zero-filled memory): xorshift would stay at 0
        a->seed = 0x9E3779B9u;
    a->seed ^= a->seed << 13;
    a->seed ^= a->seed >> 17;
    a->seed ^= a->seed << 5;
    return a->seed;
}

// The tick it counts in has changed (PLAY or STOP): it carries on from where it is, without starting again, and its
// next step falls on the new clock's next boundary, a half step or more after the last one.
static void arp_realign(arp_t *a) { a->realign = 1; }

static int arp_active(const arp_t *a) { return a->nheld > 0 || a->sounding >= 0; }

// 1 = taken (or already held); 0 = refused (a ninth note)
static int arp_press(arp_t *a, int note, int velocity) {
    int i;
    if (note < 0 || note > 127)
        return 0;
    if (a->nheld == 0)
        a->restart = 1;
    if (a->set.latch && a->down == 0)              // a new group replaces what was latched
        a->nheld = 0;
    if (a->down < 255)
        a->down++;
    a->lastvel = (uint8_t)(velocity < 1 ? 1 : velocity > 127 ? 127 : velocity);
    for (i = 0; i < a->nheld; i++)
        if (a->held[i] == note)
            return 1;
    if (a->nheld >= ARP_HELD)
        return 0;
    a->held[a->nheld++] = (uint8_t)note;
    return 1;
}

static void arp_release(arp_t *a, int note) {
    int i;
    if (a->down)
        a->down--;
    if (a->set.latch)
        return;
    for (i = 0; i < a->nheld; i++)
        if (a->held[i] == note) {
            for (; i + 1 < a->nheld; i++)
                a->held[i] = a->held[i + 1];
            a->nheld--;
            break;
        }
    if (a->nheld == 0)
        a->restart = 1;
}

// the pool in the mode's order; n notes
static int arp_pool(const arp_t *a, uint8_t *pool) {
    uint8_t base[ARP_HELD * 4];
    int nb = 0, i, j, o, n = 0;
    for (i = 0; i < a->nheld; i++) {
        uint8_t c[4];
        const int k = chord_notes(a->set.chord, a->held[i], c);
        for (j = 0; j < k; j++) {
            int dup = 0, m;
            for (m = 0; m < nb; m++)
                dup |= base[m] == c[j];
            if (!dup)
                base[nb++] = c[j];
        }
    }
    if (a->set.mode != AM_ORDER)                   // ascending (an insertion sort: at most 32)
        for (i = 1; i < nb; i++) {
            const uint8_t v = base[i];
            for (j = i - 1; j >= 0 && base[j] > v; j--)
                base[j + 1] = base[j];
            base[j + 1] = v;
        }
    for (o = 0; o < a->set.octaves; o++)
        for (i = 0; i < nb; i++)
            if (base[i] + 12 * o <= 127)
                pool[n++] = (uint8_t)(base[i] + 12 * o);
    return n;
}

static int arp_event(arp_event_t *out, int *n, int max, int on, int note, int velocity) {
    if (*n >= max)
        return 0;
    out[*n].on = (uint8_t)on;
    out[*n].note = (uint8_t)note;
    out[*n].velocity = (uint8_t)velocity;
    (*n)++;
    return 1;
}

// One tick of the clock the caller keeps (the sequencer's, or its own). Ends a note whose gate has run out; on a step
// boundary starts the next one. Offs come before ons.
static int arp_tick(arp_t *a, uint32_t tick, arp_event_t *out, int max) {
    int n = 0;
    if (a->sounding >= 0 && (a->nheld == 0 || (a->left && --a->left == 0))) {
        if (arp_event(out, &n, max, 0, a->sounding, 0) || max <= 0)
            a->sounding = -1;
    }
    if (a->nheld == 0) {
        a->restart = 1;
        return n;
    }
    {
        const int R = ARP_TICKS[a->set.rate < AL_COUNT ? a->set.rate : AL_SIXTEENTH];
        uint32_t due;
        if (a->restart || a->base_rate != a->set.rate) {
            a->base = (tick + (uint32_t)R - 1u) / (uint32_t)R * (uint32_t)R;     // the next boundary of the clock
            a->step = 0;
            a->restart = 0;
            a->base_rate = a->set.rate;
            a->age = 0xFFFFu;
            a->realign = 0;
        } else if (a->realign) {
            const uint32_t b0 = (tick + (uint32_t)R - 1u) / (uint32_t)R * (uint32_t)R;
            uint32_t b = b0;
            a->realign = 0;
            if ((uint32_t)a->age + (b0 - tick) < (uint32_t)R / 2u)
                b += (uint32_t)R;                      // too soon after the last step: the boundary after
            a->base = b - a->step * (uint32_t)R - ((a->step & 1u) ? (uint32_t)((a->set.swing - 50) * 2 * R / 100) : 0u);
        }
        if (a->age < 0xFFFFu)
            a->age++;
        due = a->base + a->step * (uint32_t)R;
        if (a->step & 1u)
            due += (uint32_t)((a->set.swing - 50) * 2 * R / 100);
        if ((int32_t)(tick - due) < 0 || (int32_t)(tick - a->base) < 0)
            return n;
        {
            uint8_t pool[ARP_POOL];
            const int np = arp_pool(a, pool);
            const uint32_t k = a->step++;
            a->age = 0;
            int idx;
            if (!np)
                return n;
            if (a->sounding >= 0 && arp_event(out, &n, max, 0, a->sounding, 0))
                a->sounding = -1;
            if (a->set.prob < 100 && (int)(arp_rand(a) % 100u) >= a->set.prob)
                return n;                          // a rest
            switch (a->set.mode) {
            case AM_DOWN: idx = np - 1 - (int)(k % (uint32_t)np); break;
            case AM_UPDN: {
                const int period = np > 1 ? 2 * np - 2 : 1, i = (int)(k % (uint32_t)period);
                idx = i < np ? i : period - i;
                break;
            }
            case AM_RAND: idx = (int)(arp_rand(a) % (uint32_t)np); break;
            default: idx = (int)(k % (uint32_t)np); break;
            }
            if (a->set.mode != AM_RAND && a->set.random && (int)(arp_rand(a) % 100u) < a->set.random)
                idx = (int)(arp_rand(a) % (uint32_t)np);
            if (a->sounding < 0 && arp_event(out, &n, max, 1, pool[idx], a->lastvel)) {
                const int len = R * a->set.gate / 100;
                a->sounding = pool[idx];
                a->left = (uint16_t)(len < 1 ? 1 : len);
            }
        }
    }
    return n;
}

// Everything it started ends; the held notes go. Returns the events.
static int arp_stop(arp_t *a, arp_event_t *out, int max) {
    int n = 0;
    if (a->sounding >= 0 && arp_event(out, &n, max, 0, a->sounding, 0))
        a->sounding = -1;
    a->nheld = 0;
    a->down = 0;
    a->restart = 1;
    return n;
}

#endif
