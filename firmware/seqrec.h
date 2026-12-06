// SPDX-License-Identifier: GPL-3.0-or-later
// Recording into the pattern (design: docs/superpowers/specs/2026-12-06-sequencer-design.md): where a played note, a drum
// hit or a turned knob lands. pos is the ticks into the lane's loop. No hardware access, no C library.
#ifndef SEQREC_H
#define SEQREC_H
#include <stdint.h>
#include "stepdetail.h"

typedef struct {
    uint8_t cursor;                                // step record: the step the next key writes
    uint8_t armed;                                 // REC is on
    uint8_t step_mode;                             // armed while stopped
    uint8_t free;                                  // keep your timing as nudge; else snap to steps
} seqrec_t;

static int sr_len(const sq_pattern_t *p, int track) {
    return track < 0 || track >= SQ_TRACKS ? 0 : p->length[track] > SQ_STEPS ? SQ_STEPS : p->length[track];
}

// the nearest step to pos, and how far pos is from it (negative: early)
static int sr_nearest(int len, int pos, int *offset) {
    const int loop = len * SQ_STEP_TICKS;
    int step;
    pos = ((pos % loop) + loop) % loop;
    step = (pos + SQ_STEP_TICKS / 2) / SQ_STEP_TICKS;
    *offset = pos - step * SQ_STEP_TICKS;
    if (step >= len)
        step = 0;
    return step;
}

static int sr_nudge(const seqrec_t *r, int offset) { return r->free ? sd_clamp(offset, -SQ_NUDGE, SQ_NUDGE) : 0; }

// the step it went to, -1 none
static int sr_note(const seqrec_t *r, sq_pattern_t *p, int track, int pos, int note, int velocity) {
    const int len = sr_len(p, track);
    int step, off;
    sq_step_t *x;
    if (!len || track < 0 || track >= SQ_SYNTHS)
        return -1;
    step = sr_nearest(len, pos, &off);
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
    step = sr_nearest(len, pos, &off);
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
