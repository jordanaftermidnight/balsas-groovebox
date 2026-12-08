// SPDX-License-Identifier: GPL-3.0-or-later
// A pattern packed small, for the flash (design: docs/superpowers/specs/2026-12-06-sequencer-design.md, Storage). Only
// what lies inside each lane's length is kept; empty steps are runs; a value at its default costs no byte. unpack
// checks everything and never writes outside the pattern. No hardware access, no C library.
#ifndef PATPACK_H
#define PATPACK_H
#include <stdint.h>
#include "seq.h"

#define PP_MAX 4080                                // a flash record: one sector less its head
#define PP_VERSION 2                               // 1: before the pattern's random; still read
#define PP_VEL 100
#define PP_LEN (SQ_STEP_TICKS / 2)

static int pp_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

typedef struct { uint8_t *p; int n, max, bad; } pp_w_t;
static void pp_put(pp_w_t *w, int b) {
    if (w->n < w->max)
        w->p[w->n] = (uint8_t)b;
    else
        w->bad = 1;
    w->n++;
}

// the lock list as it will be kept: the used ones, in order
static int pp_locks(pp_w_t *w, const sq_lock_t *lock, int slots) {
    int i, n = 0;
    for (i = 0; i < slots; i++)
        if (lock[i].id < SQ_NONE)
            n++;
    pp_put(w, n);
    for (i = 0; i < slots; i++)
        if (lock[i].id < SQ_NONE) {
            pp_put(w, lock[i].id);
            pp_put(w, lock[i].value);
        }
    return n;
}

// n bytes at most max. -1: does not fit (the buffer holds a part).
static int pp_pack(const sq_pattern_t *pat, uint8_t *out, int max) {
    pp_w_t w = {out, 0, max, 0};
    int t, s, l, i, sum = 0;
    pp_put(&w, PP_VERSION);
    pp_put(&w, pp_clamp(pat->swing, 50, 75));
    pp_put(&w, pp_clamp(pat->random, 0, 100));
    for (t = 0; t < SQ_TRACKS; t++)
        pp_put(&w, pp_clamp(pat->length[t], 0, SQ_STEPS));
    for (t = 0; t < SQ_SYNTHS; t++) {
        const int len = pp_clamp(pat->length[t], 0, SQ_STEPS);
        for (s = 0; s < len;) {
            const sq_step_t *x = &pat->synth[t][s];
            int count = pp_clamp(x->count, 0, SQ_NOTES), a, vel, ln, nudge, chance, ratchet;
            if (count == 0) {
                int run = 0;
                while (s + run < len && run < 255 && pat->synth[t][s + run].count == 0)
                    run++;
                pp_put(&w, 0);
                pp_put(&w, run);
                s += run;
                continue;
            }
            vel = pp_clamp(x->velocity, 1, 127);
            ln = pp_clamp(x->length, 1, 255);
            nudge = pp_clamp(x->nudge, -SQ_NUDGE, SQ_NUDGE);
            chance = pp_clamp(x->chance, 0, 100);
            ratchet = pp_clamp(x->ratchet, 1, 4);
            a = count | (vel != PP_VEL ? 0x08 : 0) | (ln != PP_LEN ? 0x10 : 0) | (nudge ? 0x20 : 0) | (chance != 100 ? 0x40 : 0)
                | (ratchet != 1 ? 0x80 : 0);
            pp_put(&w, a);
            for (i = 0; i < count; i++)
                pp_put(&w, x->note[i] & 127);
            if (a & 0x08) pp_put(&w, vel);
            if (a & 0x10) pp_put(&w, ln);
            if (a & 0x20) pp_put(&w, nudge & 0xFF);
            if (a & 0x40) pp_put(&w, chance);
            if (a & 0x80) pp_put(&w, ratchet);
            pp_locks(&w, x->lock, SQ_LOCKS);
            s++;
        }
    }
    {
        const int len = pp_clamp(pat->length[SQ_DRUMS], 0, SQ_STEPS);
        for (s = 0; s < len;) {
            int mask = 0;
            for (l = 0; l < SQ_LANES; l++)
                if (pat->drum[s][l].velocity)
                    mask |= 1 << l;
            if (!mask) {
                int run = 0;
                for (;;) {
                    int k, any = 0;
                    if (s + run >= len || run >= 255)
                        break;
                    for (k = 0; k < SQ_LANES; k++)
                        any |= pat->drum[s + run][k].velocity != 0;
                    if (any)
                        break;
                    run++;
                }
                pp_put(&w, 0);
                pp_put(&w, run);
                s += run;
                continue;
            }
            pp_put(&w, mask);
            for (l = 0; l < SQ_LANES; l++) {
                const sq_hit_t *h = &pat->drum[s][l];
                int a, nudge, chance, ratchet;
                if (!(mask & (1 << l)))
                    continue;
                nudge = pp_clamp(h->nudge, -SQ_NUDGE, SQ_NUDGE);
                chance = pp_clamp(h->chance, 0, 100);
                ratchet = pp_clamp(h->ratchet, 1, 4);
                a = (nudge ? 1 : 0) | (chance != 100 ? 2 : 0) | (ratchet != 1 ? 4 : 0);
                pp_put(&w, a);
                pp_put(&w, pp_clamp(h->velocity, 1, 127));
                if (a & 1) pp_put(&w, nudge & 0xFF);
                if (a & 2) pp_put(&w, chance);
                if (a & 4) pp_put(&w, ratchet);
                pp_locks(&w, h->lock, SQ_HIT_LOCKS);
            }
            s++;
        }
    }
    if (w.bad || w.n + 1 > max)
        return -1;
    for (i = 0; i < w.n; i++)
        sum += out[i];
    out[w.n] = (uint8_t)(~sum);
    return w.n + 1;
}

typedef struct { const uint8_t *p; int n, at, bad; } pp_r_t;
static int pp_get(pp_r_t *r) {
    if (r->at >= r->n) {
        r->bad = 1;
        return 0;
    }
    return r->p[r->at++];
}
static void pp_read_locks(pp_r_t *r, sq_lock_t *lock, int slots) {
    const int n = pp_get(r);
    int i;
    if (n > slots) {
        r->bad = 1;
        return;
    }
    for (i = 0; i < n && !r->bad; i++) {
        const int id = pp_get(r), v = pp_get(r);
        if (id >= SQ_NONE) {
            r->bad = 1;
            return;
        }
        lock[i].id = (uint8_t)id;
        lock[i].value = (uint8_t)v;
    }
}

// 1: the bytes carry a whole pack of a version this firmware reads (length, sum, version): nothing is changed to ask.
static int pp_valid(const uint8_t *in, int len) {
    int i, sum = 0;
    if (!in || len < 9)
        return 0;
    for (i = 0; i < len - 1; i++)
        sum += in[i];
    return in[len - 1] == (uint8_t)(~sum) && (in[0] == 1 || in[0] == 2);
}

// 1: pat is the pattern. 0: the bytes are not a pattern; pat is then clear.
static int pp_unpack(sq_pattern_t *pat, const uint8_t *in, int len) {
    pp_r_t r = {in, len > 0 ? len - 1 : 0, 0, 0};            // the last byte is the sum
    int t, s, l, sum = 0, i, version;
    sq_clear(pat);
    if (!in || len < 9)
        return 0;
    for (i = 0; i < len - 1; i++)
        sum += in[i];
    if (in[len - 1] != (uint8_t)(~sum))
        return 0;
    version = pp_get(&r);
    if (version != 1 && version != 2)
        return 0;
    pat->swing = (uint8_t)pp_clamp(pp_get(&r), 50, 75);
    if (version == 2)
        pat->random = (uint8_t)pp_clamp(pp_get(&r), 0, 100);
    for (t = 0; t < SQ_TRACKS; t++) {
        const int n = pp_get(&r);
        if (n > SQ_STEPS)
            r.bad = 1;
        pat->length[t] = (uint8_t)(n > SQ_STEPS ? 16 : n);
    }
    for (t = 0; t < SQ_SYNTHS && !r.bad; t++)
        for (s = 0; s < pat->length[t] && !r.bad;) {
            const int a = pp_get(&r);
            sq_step_t *x = &pat->synth[t][s];
            if (a == 0) {
                const int run = pp_get(&r);
                if (run < 1 || s + run > pat->length[t])
                    r.bad = 1;
                s += run;
                continue;
            }
            x->count = (uint8_t)(a & 7);
            if ((a & 7) < 1 || (a & 7) > SQ_NOTES) {
                r.bad = 1;
                break;
            }
            for (i = 0; i < x->count; i++)
                x->note[i] = (uint8_t)(pp_get(&r) & 127);
            if (a & 0x08) x->velocity = (uint8_t)pp_clamp(pp_get(&r), 1, 127);
            if (a & 0x10) x->length = (uint8_t)pp_clamp(pp_get(&r), 1, 255);
            if (a & 0x20) x->nudge = (int8_t)pp_clamp((int8_t)pp_get(&r), -SQ_NUDGE, SQ_NUDGE);
            if (a & 0x40) x->chance = (uint8_t)pp_clamp(pp_get(&r), 0, 100);
            if (a & 0x80) x->ratchet = (uint8_t)pp_clamp(pp_get(&r), 1, 4);
            pp_read_locks(&r, x->lock, SQ_LOCKS);
            s++;
        }
    for (s = 0; s < pat->length[SQ_DRUMS] && !r.bad;) {
        const int mask = pp_get(&r);
        if (mask == 0) {
            const int run = pp_get(&r);
            if (run < 1 || s + run > pat->length[SQ_DRUMS])
                r.bad = 1;
            s += run;
            continue;
        }
        for (l = 0; l < SQ_LANES && !r.bad; l++) {
            sq_hit_t *h = &pat->drum[s][l];
            int a;
            if (!(mask & (1 << l)))
                continue;
            a = pp_get(&r);
            if (a > 7) {
                r.bad = 1;
                break;
            }
            h->velocity = (uint8_t)pp_clamp(pp_get(&r), 1, 127);
            if (a & 1) h->nudge = (int8_t)pp_clamp((int8_t)pp_get(&r), -SQ_NUDGE, SQ_NUDGE);
            if (a & 2) h->chance = (uint8_t)pp_clamp(pp_get(&r), 0, 100);
            if (a & 4) h->ratchet = (uint8_t)pp_clamp(pp_get(&r), 1, 4);
            pp_read_locks(&r, h->lock, SQ_HIT_LOCKS);
        }
        s++;
    }
    if (r.bad || r.at != r.n) {
        sq_clear(pat);
        return 0;
    }
    return 1;
}

#endif
