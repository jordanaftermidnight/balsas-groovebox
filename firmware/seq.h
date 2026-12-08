// SPDX-License-Identifier: GPL-3.0-or-later
// The sequencer's timing (design draft: docs/superpowers/specs/2026-12-06-sequencer-design.md; not wired to the unit).
// A pattern and a stream of ticks in; note ons and offs, drum hits, and parameter locks out. 96 ticks a beat, a step
// (1/16) is 24. No hardware access, no C library.
#ifndef SEQ_H
#define SEQ_H
#include <stdint.h>

#define SQ_SYNTHS 5
#define SQ_DRUMS SQ_SYNTHS                         // the drum lane's track number; lane n locks as SQ_DRUMS + n
#define SQ_TRACKS (SQ_SYNTHS + 1)
#define SQ_STEPS 64
#define SQ_STEP_TICKS 24
#define SQ_NOTES 4
#define SQ_LOCKS 4
#define SQ_LANES 8
#define SQ_HIT_LOCKS 2
#define SQ_NUDGE 11                                // ticks either way
#define SQ_NONE 0xFF                               // an unused lock
#define SQ_MAX_EVENTS 256                          // one tick never needs more (swung and nudged steps can land together)

typedef struct { uint8_t id, value; } sq_lock_t;
typedef struct {
    uint8_t note[SQ_NOTES], count;                 // count 0: an empty step
    uint8_t velocity, length;                      // length in ticks
    int8_t nudge;
    uint8_t chance, ratchet;                       // chance 0..100 (more: always); ratchet 1..4 hits in the step
    sq_lock_t lock[SQ_LOCKS];
} sq_step_t;
typedef struct {
    uint8_t velocity;                              // 0: no hit
    int8_t nudge;
    uint8_t chance, ratchet;
    sq_lock_t lock[SQ_HIT_LOCKS];
} sq_hit_t;
typedef struct {
    sq_step_t synth[SQ_SYNTHS][SQ_STEPS];
    sq_hit_t drum[SQ_STEPS][SQ_LANES];
    uint8_t length[SQ_TRACKS];                     // steps, 1..64; 0: the lane is off
    uint8_t swing;                                 // 50 (none) .. 75: every second step half a step late
    uint8_t random;                                // 0..100: steps drop out and ghost notes appear, at play time (never written)
} sq_pattern_t;

// SQ_ON: track, a note, b velocity. SQ_OFF: track, a note. SQ_HIT: track = lane 0..7, a velocity.
// SQ_LOCK: track, a setting, b value. SQ_UNLOCK: track, a setting (its own value returns).
enum { SQ_ON, SQ_OFF, SQ_HIT, SQ_LOCK, SQ_UNLOCK };
typedef struct { uint8_t kind, track, a, b; } sq_event_t;

typedef struct {
    uint16_t pos[SQ_TRACKS];                       // ticks into the lane's loop
    uint32_t tick, seed;
    uint8_t playing;
    uint8_t note[SQ_SYNTHS][SQ_NOTES];
    uint16_t left[SQ_SYNTHS][SQ_NOTES];            // ticks until the off; 0: free
    uint8_t held[SQ_SYNTHS + SQ_LANES][SQ_LOCKS];  // locks in force, SQ_NONE: none
    uint8_t passed[SQ_SYNTHS + SQ_LANES];          // the last chance roll, for the ratchet hits after the first
} sq_player_t;

static void sq_clear(sq_pattern_t *p) {
    uint32_t i;
    int t, s, l;
    for (i = 0; i < sizeof *p; i++)
        ((uint8_t *)p)[i] = 0;
    for (t = 0; t < SQ_SYNTHS; t++)
        for (s = 0; s < SQ_STEPS; s++) {
            sq_step_t *x = &p->synth[t][s];
            x->velocity = 100;
            x->length = SQ_STEP_TICKS / 2;
            x->chance = 100;
            x->ratchet = 1;
            for (l = 0; l < SQ_LOCKS; l++)
                x->lock[l].id = SQ_NONE;
        }
    for (s = 0; s < SQ_STEPS; s++)
        for (t = 0; t < SQ_LANES; t++) {
            sq_hit_t *x = &p->drum[s][t];
            x->chance = 100;
            x->ratchet = 1;
            for (l = 0; l < SQ_HIT_LOCKS; l++)
                x->lock[l].id = SQ_NONE;
        }
    for (t = 0; t < SQ_TRACKS; t++)
        p->length[t] = 16;
    p->swing = 50;
}

static void sq_start(sq_player_t *q, uint32_t seed) {
    uint32_t i;
    int t, l;
    for (i = 0; i < sizeof *q; i++)
        ((uint8_t *)q)[i] = 0;
    for (t = 0; t < SQ_SYNTHS + SQ_LANES; t++)
        for (l = 0; l < SQ_LOCKS; l++)
            q->held[t][l] = SQ_NONE;
    q->seed = seed ? seed : 1u;
    q->playing = 1;
}

typedef struct { sq_event_t *out; int n, max; } sq_out_t;
static void sq_emit(sq_out_t *o, int kind, int track, int a, int b) {
    if (o->n < o->max) {
        sq_event_t *e = &o->out[o->n++];
        e->kind = (uint8_t)kind;
        e->track = (uint8_t)track;
        e->a = (uint8_t)a;
        e->b = (uint8_t)b;
    }
}

static int sq_roll(sq_player_t *q, int chance) {
    q->seed ^= q->seed << 13;
    q->seed ^= q->seed >> 17;
    q->seed ^= q->seed << 5;
    return chance >= 100 || (int)(q->seed % 100u) < chance;
}

// the next random number (the same generator as sq_roll, for a pick)
static uint32_t sq_next(sq_player_t *q) {
    q->seed ^= q->seed << 13;
    q->seed ^= q->seed >> 17;
    q->seed ^= q->seed << 5;
    return q->seed;
}

static int sq_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void sq_release(sq_player_t *q, int t, sq_out_t *o) {
    int n;
    for (n = 0; n < SQ_NOTES; n++)
        if (q->left[t][n]) {
            q->left[t][n] = 0;
            sq_emit(o, SQ_OFF, t, q->note[t][n], 0);
        }
}

// lane: 0..4 synth tracks, 5.. drum lanes. A step that plays ends the locks before it, except those it sets again.
static void sq_locks(sq_player_t *q, int lane, int track, const sq_lock_t *lock, int count, sq_out_t *o) {
    int i, j;
    for (i = 0; i < SQ_LOCKS; i++) {
        const uint8_t was = q->held[lane][i];
        if (was == SQ_NONE)
            continue;
        for (j = 0; j < count && lock[j].id != was; j++)
            ;
        if (j == count)
            sq_emit(o, SQ_UNLOCK, track, was, 0);
        q->held[lane][i] = SQ_NONE;
    }
    for (j = 0; j < count; j++)
        if (lock[j].id != SQ_NONE) {
            q->held[lane][j] = lock[j].id;
            sq_emit(o, SQ_LOCK, track, lock[j].id, lock[j].value);
        }
}

// Which ratchet hit of step s (offset off ticks) falls on this tick, -1 none. At the very start a first step nudged
// early plays at once.
static int sq_hit_now(const sq_player_t *q, int pos, int loop, int s, int off, int ratchet) {
    int k;
    for (k = 0; k < ratchet; k++) {
        int at = (s * SQ_STEP_TICKS + off + k * SQ_STEP_TICKS / ratchet) % loop;
        if (at < 0)
            at += loop;
        if (at == pos)
            return k;
    }
    return q->tick == 0 && s == 0 && off < 0 ? 0 : -1;
}

static int sq_offset(const sq_pattern_t *p, int s, int nudge) {
    const int swing = (s & 1) ? (sq_clamp(p->swing, 50, 75) - 50) * 2 * SQ_STEP_TICKS / 100 : 0;
    return swing + sq_clamp(nudge, -SQ_NUDGE, SQ_NUDGE);
}

// What a step does this tick. real: the pattern's own step (it may drop out under `random`); a ghost is played from a
// copy and never touches the pattern.
static void sq_synth_play(sq_player_t *q, const sq_pattern_t *p, int t, int s, const sq_step_t *x, int real, int pos,
                          int loop, sq_out_t *o) {
    const int count = sq_clamp(x->count, 0, SQ_NOTES), ratchet = sq_clamp(x->ratchet, 1, 4);
    int k, n, len;
    if (!count)
        return;
    k = sq_hit_now(q, pos, loop, s, sq_offset(p, s, x->nudge), ratchet);
    if (k < 0)
        return;
    if (k == 0) {
        q->passed[t] = (uint8_t)sq_roll(q, x->chance);
        if (real && q->passed[t] && p->random >= 2)         // randomise: an on step drops out
            q->passed[t] = (uint8_t)sq_roll(q, 100 - sq_clamp(p->random, 0, 100) / 2);
        if (q->passed[t]) {
            sq_release(q, t, o);
            sq_locks(q, t, t, x->lock, SQ_LOCKS, o);
        }
    }
    if (!q->passed[t])
        return;
    sq_release(q, t, o);
    len = x->length ? x->length : 1;
    if (ratchet > 1 && len > SQ_STEP_TICKS / ratchet - 1)
        len = SQ_STEP_TICKS / ratchet - 1;
    for (n = 0; n < count; n++) {
        q->note[t][n] = x->note[n] & 127u;
        q->left[t][n] = (uint16_t)len;
        sq_emit(o, SQ_ON, t, q->note[t][n], sq_clamp(x->velocity, 1, 127));
    }
}

static void sq_synth_step(sq_player_t *q, const sq_pattern_t *p, int t, int s, int pos, int loop, sq_out_t *o) {
    const sq_step_t *x = &p->synth[t][s];
    if (sq_clamp(x->count, 0, SQ_NOTES) > 0) {
        sq_synth_play(q, p, t, s, x, 1, pos, loop, o);
        return;
    }
    if (p->random >= 4 && sq_hit_now(q, pos, loop, s, sq_offset(p, s, 0), 1) == 0 &&
        sq_roll(q, sq_clamp(p->random, 0, 100) / 4)) {         // randomise: an empty step plays one of the lane's own notes
        const int len = sq_clamp(p->length[t], 0, SQ_STEPS);
        int i, on = 0, pick;
        sq_step_t ghost;
        for (i = 0; i < len; i++)
            on += sq_clamp(p->synth[t][i].count, 0, SQ_NOTES) > 0;
        if (!on)
            return;
        pick = (int)(sq_next(q) % (uint32_t)on);       // a fresh number: the roll that passed says nothing about which
        for (i = 0; i < len; i++)
            if (sq_clamp(p->synth[t][i].count, 0, SQ_NOTES) > 0 && !pick--)
                break;
        ghost = p->synth[t][i];
        ghost.count = 1;
        ghost.velocity = 100;
        ghost.length = SQ_STEP_TICKS / 2;
        ghost.nudge = 0;
        ghost.chance = 100;
        ghost.ratchet = 1;
        for (i = 0; i < SQ_LOCKS; i++)
            ghost.lock[i].id = SQ_NONE;
        sq_synth_play(q, p, t, s, &ghost, 0, pos, loop, o);
    }
}

static void sq_drum_play(sq_player_t *q, const sq_pattern_t *p, int s, int l, const sq_hit_t *x, int real, int pos,
                         int loop, sq_out_t *o) {
    const int lane = SQ_SYNTHS + l;
    int k;
    if (!x->velocity)
        return;
    k = sq_hit_now(q, pos, loop, s, sq_offset(p, s, x->nudge), sq_clamp(x->ratchet, 1, 4));
    if (k < 0)
        return;
    if (k == 0) {
        q->passed[lane] = (uint8_t)sq_roll(q, x->chance);
        if (real && q->passed[lane] && p->random >= 2)
            q->passed[lane] = (uint8_t)sq_roll(q, 100 - sq_clamp(p->random, 0, 100) / 2);
        if (q->passed[lane])
            sq_locks(q, lane, SQ_DRUMS + l, x->lock, SQ_HIT_LOCKS, o);
    }
    if (q->passed[lane])
        sq_emit(o, SQ_HIT, l, sq_clamp(x->velocity, 1, 127), 0);
}

static void sq_drum_step(sq_player_t *q, const sq_pattern_t *p, int s, int pos, int loop, sq_out_t *o) {
    int l;
    for (l = 0; l < SQ_LANES; l++) {
        const sq_hit_t *x = &p->drum[s][l];
        if (x->velocity) {
            sq_drum_play(q, p, s, l, x, 1, pos, loop, o);
        } else if (p->random >= 4 && sq_hit_now(q, pos, loop, s, sq_offset(p, s, 0), 1) == 0 &&
                   sq_roll(q, sq_clamp(p->random, 0, 100) / 4)) {   // randomise: a lane that has hits may play one more
            const int len = sq_clamp(p->length[SQ_DRUMS], 0, SQ_STEPS);
            int i, has = 0;
            for (i = 0; i < len && !has; i++)
                has = p->drum[i][l].velocity != 0;
            if (has) {
                sq_hit_t ghost = {70, 0, 100, 1, {{SQ_NONE, 0}, {SQ_NONE, 0}}};
                sq_drum_play(q, p, s, l, &ghost, 0, pos, loop, o);
            }
        }
    }
}

// The events of this tick; then the player is at the next one. Returns how many.
static int sq_tick(sq_player_t *q, const sq_pattern_t *p, sq_event_t *out, int max) {
    sq_out_t o = {out, 0, max};
    int t, n, i;
    if (!q->playing)
        return 0;
    for (t = 0; t < SQ_SYNTHS; t++)                  // notes that end now
        for (n = 0; n < SQ_NOTES; n++)
            if (q->left[t][n] && !--q->left[t][n])
                sq_emit(&o, SQ_OFF, t, q->note[t][n], 0);
    for (t = 0; t < SQ_TRACKS; t++) {
        const int steps = sq_clamp(p->length[t], 0, SQ_STEPS), loop = steps * SQ_STEP_TICKS;
        int pos, here, near[3];
        if (!steps)
            continue;
        pos = q->pos[t] % loop;                       // the length may have changed
        here = pos / SQ_STEP_TICKS;
        near[0] = (here + steps - 1) % steps;         // swung and nudged steps reach into their neighbours
        near[1] = here;
        near[2] = (here + 1) % steps;
        for (i = 0; i < 3; i++) {
            if ((i > 0 && near[i] == near[0]) || (i > 1 && near[i] == near[1]))
                continue;                             // a loop shorter than three steps
            if (t < SQ_SYNTHS)
                sq_synth_step(q, p, t, near[i], pos, loop, &o);
            else
                sq_drum_step(q, p, near[i], pos, loop, &o);
        }
        q->pos[t] = (uint16_t)((pos + 1) % loop);
    }
    q->tick++;
    return o.n;
}

// Let go of the locks a lane has in force (its steps changed under them): lane 0..4 a synth part, 5..12 a drum lane.
static int sq_unlock_lane(sq_player_t *q, int lane, sq_event_t *out, int max) {
    sq_out_t o = {out, 0, max};
    if (lane < 0 || lane >= SQ_SYNTHS + SQ_LANES)
        return 0;
    sq_locks(q, lane, lane, 0, 0, &o);
    return o.n;
}

// Stop: every note off, every lock gone.
static int sq_stop(sq_player_t *q, sq_event_t *out, int max) {
    sq_out_t o = {out, 0, max};
    int t, l;
    if (!q->playing)
        return 0;
    for (t = 0; t < SQ_SYNTHS; t++)
        sq_release(q, t, &o);
    for (t = 0; t < SQ_SYNTHS; t++)
        sq_locks(q, t, t, 0, 0, &o);
    for (l = 0; l < SQ_LANES; l++)
        sq_locks(q, SQ_SYNTHS + l, SQ_DRUMS + l, 0, 0, &o);
    q->playing = 0;
    return o.n;
}

// A new pattern takes over on a bar line (the song chain): every note off, every lock gone, every lane back at its first step,
// and the player goes on with the same tick count. A stopped player stays stopped.
static int sq_switch(sq_player_t *q, sq_event_t *out, int max) {
    int t, n;
    if (!q->playing)
        return 0;
    n = sq_stop(q, out, max);
    for (t = 0; t < SQ_TRACKS; t++)
        q->pos[t] = 0;
    q->playing = 1;
    return n;
}

// The ticks that fall in the next `samples` of audio at 44100 Hz: 96 a beat. Never more than one in 32 samples up to
// 300 BPM. left: samples until the next tick starts.
typedef struct { float left; } sq_clock_t;
static void sq_clock_reset(sq_clock_t *c) { c->left = 0.f; }               // a tick at once
static int sq_clock_ticks(sq_clock_t *c, float bpm, int samples) {
    const float per = 44100.f * 60.f / (96.f * (bpm >= 20.f && bpm <= 300.f ? bpm : bpm > 300.f ? 300.f : 20.f));
    int n = 0;
    if (!(c->left >= 0.f && c->left < 1e6f))
        c->left = 0.f;
    while (c->left < (float)samples) {
        n++;
        c->left += per;
    }
    c->left -= (float)samples;
    return n;
}

// Following MIDI clock (24 a beat, so 4 ticks a clock): the free-running ticks may stay at most 3 ahead of the clocks
// and are made up when behind, so the pattern cannot drift from the clock whatever the tempo estimate says.
typedef struct { uint32_t base, done; } sq_follow_t;
static void sq_follow_reset(sq_follow_t *f, uint32_t clocks) { f->base = clocks; f->done = 0; }
static int sq_follow(sq_follow_t *f, uint32_t clocks, int free_ticks) {
    const long long target = 4ll * (long long)(uint32_t)(clocks - f->base), done = (long long)f->done;
    long long n = free_ticks;
    if (done + n > target + 3)
        n = done > target + 3 ? 0 : target + 3 - done;
    else if (done + n < target)
        n = target - done;
    n = n > 16 ? 16 : n < 0 ? 0 : n;
    f->done = (uint32_t)(done + n);
    return (int)n;
}

#endif
