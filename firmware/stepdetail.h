// SPDX-License-Identifier: GPL-3.0-or-later
// Shaping one step of the pattern: velocity, length, chance, ratchet, nudge and parameter locks (design:
// docs/superpowers/specs/2026-12-06-sequencer-design.md). No hardware access, no C library.
#ifndef STEPDETAIL_H
#define STEPDETAIL_H
#include <stdint.h>
#include "seq.h"

enum { SD_VELOCITY, SD_LENGTH, SD_CHANCE, SD_RATCHET, SD_NUDGE };
#define SD_MAX_LENGTH 192                          // ticks: two beats

static int sd_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// returns the new value of what, from the old one
static int sd_value(int what, int now, int detents) {
    switch (what) {
    case SD_VELOCITY: return sd_clamp(now + detents * 4, 1, 127);
    case SD_LENGTH: return sd_clamp(now + detents * 2, 1, SD_MAX_LENGTH);
    case SD_CHANCE: return sd_clamp(now + detents * 5, 0, 100);
    case SD_RATCHET: return sd_clamp(now + detents, 1, 4);
    case SD_NUDGE: return sd_clamp(now + detents, -SQ_NUDGE, SQ_NUDGE);
    }
    return now;
}

static void sd_step_adjust(sq_step_t *x, int what, int detents) {
    switch (what) {
    case SD_VELOCITY: x->velocity = (uint8_t)sd_value(what, x->velocity, detents); break;
    case SD_LENGTH: x->length = (uint8_t)sd_value(what, x->length, detents); break;
    case SD_CHANCE: x->chance = (uint8_t)sd_value(what, x->chance, detents); break;
    case SD_RATCHET: x->ratchet = (uint8_t)sd_value(what, x->ratchet, detents); break;
    case SD_NUDGE: x->nudge = (int8_t)sd_value(what, x->nudge, detents); break;
    }
}

static void sd_hit_adjust(sq_hit_t *x, int what, int detents) {
    switch (what) {
    case SD_VELOCITY: x->velocity = (uint8_t)sd_value(what, x->velocity ? x->velocity : 1, detents); break;   // never off
    case SD_CHANCE: x->chance = (uint8_t)sd_value(what, x->chance, detents); break;
    case SD_RATCHET: x->ratchet = (uint8_t)sd_value(what, x->ratchet, detents); break;
    case SD_NUDGE: x->nudge = (int8_t)sd_value(what, x->nudge, detents); break;
    default: break;                                // a hit has no length
    }
}

// Add a lock (its value starts at base) or move the one with this id. 0: no room, or no id.
static int sd_lock_set(sq_lock_t *lock, int slots, int id, int base, int detents, int min, int max, int step) {
    int i, free = -1;
    if (id < 0 || id >= SQ_NONE)
        return 0;
    for (i = 0; i < slots; i++) {
        if (lock[i].id == id) {
            lock[i].value = (uint8_t)sd_clamp(lock[i].value + detents * step, min, max);
            return 1;
        }
        if (lock[i].id == SQ_NONE && free < 0)
            free = i;
    }
    if (free < 0)
        return 0;
    lock[free].id = (uint8_t)id;
    lock[free].value = (uint8_t)sd_clamp(base + detents * step, min, max);
    return 1;
}

static void sd_locks_clear(sq_lock_t *lock, int slots) {
    int i;
    for (i = 0; i < slots; i++) {
        lock[i].id = SQ_NONE;
        lock[i].value = 0;
    }
}

static void sd_step_reset(sq_step_t *x) {
    x->velocity = 100;
    x->length = SQ_STEP_TICKS / 2;
    x->nudge = 0;
    x->chance = 100;
    x->ratchet = 1;
    sd_locks_clear(x->lock, SQ_LOCKS);
}

static void sd_hit_reset(sq_hit_t *x) {
    if (x->velocity)
        x->velocity = 100;                         // an on hit stays on, at the default
    x->nudge = 0;
    x->chance = 100;
    x->ratchet = 1;
    sd_locks_clear(x->lock, SQ_HIT_LOCKS);
}

#endif
