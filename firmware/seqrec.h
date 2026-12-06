// SPDX-License-Identifier: GPL-3.0-or-later
// Recording into the pattern (design: docs/superpowers/specs/2026-12-06-sequencer-design.md): where a played note, a drum
// hit or a turned knob lands. pos is the ticks into the lane's loop. No hardware access, no C library.
#ifndef SEQREC_H
#define SEQREC_H
#include <stdint.h>
#include "stepdetail.h"

// The record mode (saved as the state's rec_free, so 0 and 1 keep what they always meant): snapped to a grid of steps,
// or FREE: keeping your timing as nudge.
enum { SR_SIXTEENTH = 0, SR_FREE = 1, SR_EIGHTH = 2, SR_QUARTER = 3 };

typedef struct {
    uint8_t cursor;                                // step record: the step the next key writes
    uint8_t armed;                                 // REC is on
    uint8_t step_mode;                             // armed while stopped
    uint8_t mode;                                  // SR_*
} seqrec_t;

static int sr_grid(const seqrec_t *r) { return r->mode == SR_QUARTER ? 4 : r->mode == SR_EIGHTH ? 2 : 1; }   // steps
// K3: -1 towards the coarser grids (1/4), 1 towards FREE. 1 = it changed
static int sr_mode_turn(seqrec_t *r, int dir) {
    static const uint8_t order[4] = {SR_QUARTER, SR_EIGHTH, SR_SIXTEENTH, SR_FREE};
    int i = 0, to;
    while (i < 3 && order[i] != r->mode)
        i++;
    to = i + (dir > 0 ? 1 : -1);
    if (to < 0 || to > 3)
        return 0;
    r->mode = order[to];
    return 1;
}

static int sr_len(const sq_pattern_t *p, int track) {
    return track < 0 || track >= SQ_TRACKS ? 0 : p->length[track] > SQ_STEPS ? SQ_STEPS : p->length[track];
}

// the nearest step of the grid (every `grid` steps) to pos, and how far pos is from it (negative: early)
static int sr_nearest_grid(int len, int pos, int grid, int *offset) {
    const int loop = len * SQ_STEP_TICKS, cell = grid * SQ_STEP_TICKS;
    int step;
    pos = ((pos % loop) + loop) % loop;
    step = (pos + cell / 2) / cell * grid;
    *offset = pos - step * SQ_STEP_TICKS;
    if (step >= len)
        step = 0;
    return step;
}
static int sr_nearest(int len, int pos, int *offset) { return sr_nearest_grid(len, pos, 1, offset); }

static int sr_nudge(const seqrec_t *r, int offset) { return r->mode == SR_FREE ? sd_clamp(offset, -SQ_NUDGE, SQ_NUDGE) : 0; }
static int sr_place(const seqrec_t *r, int len, int pos, int *offset) {
    return sr_nearest_grid(len, pos, r->mode == SR_FREE ? 1 : sr_grid(r), offset);
}

// CLEAR: every step of the lane (track 0..4, or SQ_DRUMS for all the drum lanes) is empty and plain again; its length and
// the pattern's swing stay. How many steps or hits were on.
static int sr_clear_track(sq_pattern_t *p, int track) {
    int s, l, n = 0;
    if (track < 0 || track > SQ_DRUMS)
        return 0;
    for (s = 0; s < SQ_STEPS; s++) {
        if (track < SQ_DRUMS) {
            sq_step_t *x = &p->synth[track][s];
            n += x->count != 0;
            x->count = 0;
            sd_step_reset(x);
        } else {
            for (l = 0; l < SQ_LANES; l++) {
                sq_hit_t *h = &p->drum[s][l];
                n += h->velocity != 0;
                h->velocity = 0;
                sd_hit_reset(h);
                h->velocity = 0;                   // sd_hit_reset keeps a hit on at the default; here it goes
            }
        }
    }
    return n;
}

// QUANTIZE: the lane's steps (track 0..4, or SQ_DRUMS for the drum lanes) go back on the grid: no nudge. How many moved.
static int sr_quantize(sq_pattern_t *p, int track) {
    const int len = sr_len(p, track);
    int s, l, n = 0;
    if (track < 0 || track > SQ_DRUMS)
        return 0;
    for (s = 0; s < len; s++) {
        if (track < SQ_DRUMS) {
            sq_step_t *x = &p->synth[track][s];
            if (x->count && x->nudge) {
                x->nudge = 0;
                n++;
            }
        } else {
            for (l = 0; l < SQ_LANES; l++) {
                sq_hit_t *h = &p->drum[s][l];
                if (h->velocity && h->nudge) {
                    h->nudge = 0;
                    n++;
                }
            }
        }
    }
    return n;
}

// the step it went to, -1 none
static int sr_note(const seqrec_t *r, sq_pattern_t *p, int track, int pos, int note, int velocity) {
    const int len = sr_len(p, track);
    int step, off;
    sq_step_t *x;
    if (!len || track < 0 || track >= SQ_SYNTHS)
        return -1;
    step = sr_place(r, len, pos, &off);
    x = &p->synth[track][step];
    x->note[0] = (uint8_t)(note & 127);
    x->count = 1;
    x->velocity = (uint8_t)sd_clamp(velocity, 1, 127);
    x->nudge = (int8_t)sr_nudge(r, off);
    return step;
}

// The key was let go: the note it recorded lasts as long as the key was held (ticks). 1 = set; an empty step, or one
// beyond the lane's length now, takes nothing.
static int sr_length(sq_pattern_t *p, int track, int step, int ticks) {
    const int len = sr_len(p, track);
    if (track < 0 || track >= SQ_SYNTHS || step < 0 || step >= len || !p->synth[track][step].count)
        return 0;
    p->synth[track][step].length = (uint8_t)sd_clamp(ticks, 1, SD_MAX_LENGTH);
    return 1;
}

static void sr_hit(const seqrec_t *r, sq_pattern_t *p, int lane, int pos, int velocity) {
    const int len = sr_len(p, SQ_DRUMS);
    int step, off;
    sq_hit_t *h;
    if (!len || lane < 0 || lane >= SQ_LANES)
        return;
    step = sr_place(r, len, pos, &off);
    h = &p->drum[step][lane];
    h->velocity = (uint8_t)sd_clamp(velocity, 1, 127);
    h->nudge = (int8_t)sr_nudge(r, off);
}

// step record: the cursor's step gets the note with default detail; -1: the lane is off
static int sr_step_note(seqrec_t *r, sq_pattern_t *p, int track, int note) {
    const int len = sr_len(p, track);
    int step;
    sq_step_t *x;
    if (!len || track < 0 || track >= SQ_SYNTHS)
        return -1;
    step = r->cursor % len;
    x = &p->synth[track][step];
    sd_step_reset(x);
    x->note[0] = (uint8_t)(note & 127);
    x->count = 1;
    r->cursor = (uint8_t)((step + 1) % len);
    return step;
}
static void sr_rest(seqrec_t *r, const sq_pattern_t *p, int track) {
    const int len = sr_len(p, track);
    if (len)
        r->cursor = (uint8_t)((r->cursor % len + 1) % len);
}
static void sr_hit_step(seqrec_t *r, sq_pattern_t *p, int lane, int velocity) {
    const int len = sr_len(p, SQ_DRUMS);
    int step;
    sq_hit_t *h;
    if (!len || lane < 0 || lane >= SQ_LANES)
        return;
    step = r->cursor % len;
    h = &p->drum[step][lane];
    sd_hit_reset(h);
    h->velocity = (uint8_t)sd_clamp(velocity, 1, 127);
    r->cursor = (uint8_t)((step + 1) % len);
}

static int sr_put_lock(sq_lock_t *lock, int slots, int id, int value) {
    int i, free = -1;
    for (i = 0; i < slots; i++) {
        if (lock[i].id == id) {
            lock[i].value = (uint8_t)value;
            return 1;
        }
        if (lock[i].id == SQ_NONE && free < 0)
            free = i;
    }
    if (free < 0)
        return 0;
    lock[free].id = (uint8_t)id;
    lock[free].value = (uint8_t)value;
    return 1;
}

// motion record: a lock on the step nearest pos that has a note (track 0..4) or a hit (SQ_DRUMS + lane). 1: written
static int sr_lock(sq_pattern_t *p, int track, int pos, int id, int value) {
    const int drum = track >= SQ_DRUMS, lane = track - SQ_DRUMS, len = sr_len(p, drum ? SQ_DRUMS : track);
    int step, off, d;
    if (!len || track < 0 || track >= SQ_DRUMS + SQ_LANES || id < 0 || id >= SQ_NONE)
        return 0;
    step = sr_nearest(len, pos, &off);
    for (d = 0; d < len; d++) {                    // outwards from the nearest step, later one first
        int k;
        for (k = 0; k < 2; k++) {
            const int at = ((step + (k ? -d : d)) % len + len) % len;
            if (drum ? p->drum[at][lane].velocity != 0 : p->synth[track][at].count != 0)
                return drum ? sr_put_lock(p->drum[at][lane].lock, SQ_HIT_LOCKS, id, value)
                            : sr_put_lock(p->synth[track][at].lock, SQ_LOCKS, id, value);
        }
    }
    return 0;
}

#endif
