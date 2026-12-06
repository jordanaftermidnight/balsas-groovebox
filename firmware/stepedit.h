// SPDX-License-Identifier: GPL-3.0-or-later
// The step view's keys (design: docs/superpowers/specs/2026-12-06-sequencer-design.md). While it is open the 16 white
// keys are the 16 steps of a page. A tap switches a step on or off; holding a step and playing another key sets its
// note (part 4: its chord). On the drums the black keys choose the lane. No hardware access, no C library.
#ifndef STEPEDIT_H
#define STEPEDIT_H
#include <stdint.h>
#include "seq.h"

#define SE_DEFAULT_NOTE 60
#define SE_DEFAULT_VELOCITY 100
#define SE_CHORD_TRACK 2                           // part 4 has four voices: its steps hold chords

typedef struct {
    uint16_t held;                                 // step keys (0..15) now down
    uint16_t acted;                                // of those, the ones a note was set for: their release toggles nothing
    uint8_t page, lane;                            // page 0..3; the drum lane the steps belong to
    uint8_t last_note[SQ_SYNTHS];                  // what a tapped-on step gets
} stepedit_t;

// the 27 keys from the lowest F: F G A B C D E F G A B C D E F G are the white ones
static int se_white(int key) {
    const int pc = (53 + key) % 12;
    return pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11;
}
static int se_step_of_key(int key) {
    int k, n = 0;
    if (key < 0 || key > 26 || !se_white(key))
        return -1;
    for (k = 0; k < key; k++)
        n += se_white(k);
    return n;
}
static int se_lane_of_key(int key) {
    int k, n = 0;
    if (key < 0 || key > 26 || se_white(key))
        return -1;
    for (k = 0; k < key; k++)
        n += !se_white(k);
    return n < SQ_LANES ? n : -1;
}

static void se_init(stepedit_t *se) {
    int t;
    se->held = se->acted = 0;
    se->page = se->lane = 0;
    for (t = 0; t < SQ_SYNTHS; t++)
        se->last_note[t] = SE_DEFAULT_NOTE;
}

static int se_length(const sq_pattern_t *p, int track) {
    const int n = p->length[track];
    return n > SQ_STEPS ? SQ_STEPS : n;
}

static void se_chord(sq_step_t *x, int note) {
    int c = x->count > SQ_NOTES ? SQ_NOTES : x->count, i, j;
    for (i = 0; i < c && x->note[i] != note; i++)
        ;
    if (i < c) {                                   // there already: take it out, but never the last one
        if (c > 1) {
            for (j = i + 1; j < c; j++)
                x->note[j - 1] = x->note[j];
            x->count = (uint8_t)(c - 1);
        }
    } else if (c < SQ_NOTES) {
        x->note[c] = (uint8_t)note;
        x->count = (uint8_t)(c + 1);
    }
}

static void se_key_down(stepedit_t *se, sq_pattern_t *p, int track, int key, int note) {
    const int s = se_step_of_key(key), len = track >= 0 && track <= SQ_DRUMS ? se_length(p, track) : 0;
    if (key < 0 || key > 26 || track < 0 || track > SQ_DRUMS)
        return;
    if (note >= 0)
        note &= 127;
    if (track == SQ_DRUMS) {
        if (s < 0) {
            const int lane = se_lane_of_key(key);
            if (lane >= 0) {
                se->lane = (uint8_t)lane;
                se->acted |= se->held;             // a step held meanwhile is not toggled: it was another lane's
            }
        } else if (se->page * 16 + s < len) {
            se->held |= (uint16_t)(1u << s);
        }
        return;
    }
    if (se->held) {                                // a step is held: this key is a note for it
        int hs = 0, step;
        sq_step_t *x;
        if (note < 0)
            return;                                // (a key that plays no note: FOLD's black keys)
        while (!((se->held >> hs) & 1u))
            hs++;
        step = se->page * 16 + hs;
        if (step >= len)
            return;
        x = &p->synth[track][step];
        if (track == SE_CHORD_TRACK && ((se->acted >> hs) & 1u)) {
            se_chord(x, note);
        } else {
            x->note[0] = (uint8_t)note;
            x->count = 1;
        }
        se->acted |= (uint16_t)(1u << hs);
        se->last_note[track] = (uint8_t)note;
        return;
    }
    if (s >= 0 && se->page * 16 + s < len)
        se->held |= (uint16_t)(1u << s);
}

static void se_key_up(stepedit_t *se, sq_pattern_t *p, int track, int key) {
    const int s = se_step_of_key(key);
    int step;
    if (s < 0 || track < 0 || track > SQ_DRUMS || !((se->held >> s) & 1u))
        return;
    se->held &= (uint16_t)~(1u << s);
    if ((se->acted >> s) & 1u) {
        se->acted &= (uint16_t)~(1u << s);
        return;
    }
    step = se->page * 16 + s;
    if (step >= se_length(p, track))
        return;
    if (track == SQ_DRUMS) {
        sq_hit_t *h = &p->drum[step][se->lane & 7];
        h->velocity = h->velocity ? 0 : SE_DEFAULT_VELOCITY;
    } else {
        sq_step_t *x = &p->synth[track][step];
        if (x->count) {
            x->count = 0;
        } else {
            x->note[0] = se->last_note[track];
            x->count = 1;
        }
    }
}

// dir -1 or 1 (more: further): the page, within the lane's steps. 1 to 4 pages.
static void se_page(stepedit_t *se, int dir, int steps) {
    int pages = steps <= 0 ? 1 : (steps + 15) / 16, now = se->page + dir;
    if (pages > 4)
        pages = 4;
    now = now < 0 ? 0 : now >= pages ? pages - 1 : now;
    if (now != se->page) {
        se->page = (uint8_t)now;
        se->held = se->acted = 0;                  // what was held belongs to the page before
    }
}

// bit i: step key i of this page is on
static uint16_t se_lights(const stepedit_t *se, const sq_pattern_t *p, int track) {
    uint16_t bits = 0;
    int i, len;
    if (track < 0 || track > SQ_DRUMS)
        return 0;
    len = se_length(p, track);
    for (i = 0; i < 16; i++) {
        const int step = se->page * 16 + i;
        if (step >= len)
            break;
        if (track == SQ_DRUMS ? p->drum[step][se->lane & 7].velocity : p->synth[track][step].count)
            bits |= (uint16_t)(1u << i);
    }
    return bits;
}

// bit i: step key i of this page is inside the lane's length
static uint16_t se_valid(const stepedit_t *se, const sq_pattern_t *p, int track) {
    uint16_t bits = 0;
    int i;
    if (track < 0 || track > SQ_DRUMS)
        return 0;
    for (i = 0; i < 16 && se->page * 16 + i < se_length(p, track); i++)
        bits |= (uint16_t)(1u << i);
    return bits;
}

#endif
