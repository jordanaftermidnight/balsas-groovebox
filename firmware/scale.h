// SPDX-License-Identifier: GPL-3.0-or-later
// Key and scale: which notes belong, where an outside note goes, what a panel key plays, and which input note holds
// which sounding note. The twelve scales are Balsas's. Include after audio_logic.h. No hardware access.
#ifndef SCALE_H
#define SCALE_H
#include <stdint.h>

enum { SCALE_SNAP, SCALE_FOLD };
#define SCALE_COUNT 12
typedef struct { uint8_t key, scale, mode; } scaling_t;      // key 0 = C; scale 0 = chromatic: off

// bit i: the note i semitones above the root belongs
static const uint16_t SCALE_MASK[SCALE_COUNT] = {0x0FFF, 0x0AB5, 0x05AD, 0x06AD, 0x0295, 0x04A9,
                                                 0x04E9, 0x0555, 0x09AD, 0x05AB, 0x0AD5, 0x06B5};

static const char *scale_name(int scale) {
    static const char *const name[SCALE_COUNT] = {"CHROMATIC", "MAJOR", "MINOR", "DORIAN", "PENT MAJ", "PENT MIN",
                                                  "BLUES", "WHOLE TONE", "HARM MINOR", "PHRYGIAN", "LYDIAN",
                                                  "MIXOLYDIAN"};
    return name[scale >= 0 && scale < SCALE_COUNT ? scale : 0];
}
static const char *key_name(int key) {
    static const char *const name[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return name[key >= 0 && key < 12 ? key : 0];
}

static int scale_has(const scaling_t *s, int note) {
    int step = (note - s->key + 144) % 12;
    return (SCALE_MASK[s->scale < SCALE_COUNT ? s->scale : 0] >> step) & 1;
}
// the nearest note in the scale; a tie goes down
static int scale_snap(const scaling_t *s, int note) {
    int d;
    for (d = 0; d < 12; d++) {
        if (note - d >= 0 && scale_has(s, note - d))
            return note - d;
        if (note + d <= 127 && scale_has(s, note + d))
            return note + d;
    }
    return note;
}

static int scale_white(int key) {                           // key 0 = the lowest F
    int step = key % 12;
    return !(step == 1 || step == 3 || step == 5 || step == 8 || step == 10);
}

// What panel key 0..26 plays, octave -3..+3; -1 = nothing (a black key in FOLD). FOLD: the lowest white key plays the
// first root at or above note 53, each next white key one scale step up.
static int scale_key(const scaling_t *s, int key, int octave) {
    int note, i, degree = 0, root;
    if (key < 0 || key >= 27)
        return -1;
    if (!s->scale) {
        note = KEY_BASE_NOTE + key + 12 * octave;
    } else if (s->mode != SCALE_FOLD) {
        return scale_snap(s, KEY_BASE_NOTE + key + 12 * octave);
    } else {
        if (!scale_white(key))
            return -1;
        for (i = 0; i < key; i++)
            degree += scale_white(i);
        for (root = KEY_BASE_NOTE; root % 12 != s->key % 12; root++)
            ;
        note = root + 12 * octave;
        while (degree > 0)                                  // one scale step up each time
            if (scale_has(s, ++note))
                degree--;
    }
    while (note > 127)
        note -= 12;
    while (note < 0)
        note += 12;
    return note;
}

// What each input note started, so that its release stops that, whatever the key or scale is by then. Two inputs on
// one note keep it sounding until both are released.
typedef struct { int8_t from[128]; } notemap_t;

static void notemap_reset(notemap_t *m) {
    int i;
    for (i = 0; i < 128; i++)
        m->from[i] = -1;
}
// returns the note to start, -1 for none. A repeated press of an input keeps what it started.
static int notemap_on(notemap_t *m, int in, int out) {
    if (in < 0 || in > 127 || out < 0 || out > 127)
        return -1;
    if (m->from[in] < 0)
        m->from[in] = (int8_t)out;
    return m->from[in];
}
// returns the note to stop, -1 for none (nothing started, or another input still holds it)
static int notemap_off(notemap_t *m, int in) {
    int note, i;
    if (in < 0 || in > 127 || m->from[in] < 0)
        return -1;
    note = m->from[in];
    m->from[in] = -1;
    for (i = 0; i < 128; i++)
        if (m->from[i] == note)
            return -1;
    return note;
}

#endif
