// SPDX-License-Identifier: GPL-3.0-or-later
// The parameter locks in force: per lane (0..4 synth parts, 5..12 drum lanes) a setting id and the value it is held at.
// The sequencer fills it from its lock events; the sound is rebuilt from the base values with the locks laid over, so
// the sound's own values are never touched. No hardware access, no C library.
#ifndef LOCKMIX_H
#define LOCKMIX_H
#include <stdint.h>

#define LM_LANES 13
#define LM_IDS 32

typedef struct {
    uint32_t mask[LM_LANES];                       // bit id: that setting is locked
    uint8_t value[LM_LANES][LM_IDS];
    uint16_t dirty;                                // bit lane: changed since lm_take
    uint8_t taken[LM_LANES];                       // the lanes the last lm_next gave
} lockmix_t;

static void lm_clear(lockmix_t *m) {
    int l, i;
    for (l = 0; l < LM_LANES; l++) {
        if (m->mask[l])
            m->dirty |= (uint16_t)(1u << l);
        m->mask[l] = 0;
        for (i = 0; i < LM_IDS; i++)
            m->value[l][i] = 0;
    }
}
static void lm_lock(lockmix_t *m, int lane, int id, int value) {
    if (lane < 0 || lane >= LM_LANES || id < 0 || id >= LM_IDS)
        return;
    if (((m->mask[lane] >> id) & 1u) && m->value[lane][id] == (uint8_t)value)
        return;                                    // as it was: the sound needs nothing
    m->mask[lane] |= 1u << id;
    m->value[lane][id] = (uint8_t)value;
    m->dirty |= (uint16_t)(1u << lane);
}
static void lm_unlock(lockmix_t *m, int lane, int id) {
    if (lane < 0 || lane >= LM_LANES || id < 0 || id >= LM_IDS)
        return;
    if (!((m->mask[lane] >> id) & 1u))
        return;
    m->mask[lane] &= ~(1u << id);
    m->dirty |= (uint16_t)(1u << lane);
}
static int lm_dirty(const lockmix_t *m, int lane) { return lane >= 0 && lane < LM_LANES && ((m->dirty >> lane) & 1u); }
static void lm_take(lockmix_t *m, int lane) {
    if (lane >= 0 && lane < LM_LANES)
        m->dirty &= (uint16_t)~(1u << lane);
}
// Take up to max dirty lanes, going round from *at, so one slice never rebuilds them all. seen[lane] counts each taken
// lane (for the test, may be 0). Returns how many; the lanes are in lane_out order of the loop below.
static int lm_next(lockmix_t *m, int *at, int max, int *seen) {
    int n = 0, i;
    for (i = 0; i < LM_LANES && n < max; i++) {
        const int lane = (*at + i) % LM_LANES;
        if (lm_dirty(m, lane)) {
            lm_take(m, lane);
            if (seen)
                seen[lane]++;
            m->taken[n++] = (uint8_t)lane;
        }
    }
    if (n)
        *at = (m->taken[n - 1] + 1) % LM_LANES;
    return n;
}
// out[0..count): base with the locked ids replaced
static void lm_values(const lockmix_t *m, int lane, const uint8_t *base, uint8_t *out, int count) {
    int i;
    for (i = 0; i < count; i++)
        out[i] = lane >= 0 && lane < LM_LANES && i < LM_IDS && ((m->mask[lane] >> i) & 1u) ? m->value[lane][i] : base[i];
}

#endif
