// SPDX-License-Identifier: GPL-3.0-or-later
// Chords built on one key: exact intervals above the root, whatever the scale. No hardware access, no C library.
#ifndef CHORD_H
#define CHORD_H
#include <stdint.h>

enum { CH_OFF, CH_MAJ, CH_MIN, CH_7, CH_MIN7, CH_MAJ7, CH_SUS2, CH_SUS4, CH_DIM, CH_5, CH_COUNT };

// The notes of the chord of `type` on `root`, root first, only those that exist (0..127). Returns how many: 1 for
// CH_OFF or a type that is not one. A root outside 0..127 is brought into it.
static int chord_notes(int type, int root, uint8_t out[4]) {
    static const int8_t iv[CH_COUNT][4] = {{0, -1, -1, -1}, {0, 4, 7, -1}, {0, 3, 7, -1}, {0, 4, 7, 10}, {0, 3, 7, 10},
                                           {0, 4, 7, 11}, {0, 2, 7, -1}, {0, 5, 7, -1}, {0, 3, 6, -1}, {0, 7, -1, -1}};
    int i, n = 0;
    root = root < 0 ? 0 : root > 127 ? 127 : root;
    if (type < 0 || type >= CH_COUNT)
        type = CH_OFF;
    for (i = 0; i < 4 && iv[type][i] >= 0; i++)
        if (root + iv[type][i] <= 127)
            out[n++] = (uint8_t)(root + iv[type][i]);
    return n;
}

static const char *chord_name(int type) {
    static const char *const name[CH_COUNT] = {"OFF", "MAJ", "MIN", "7", "MIN7", "MAJ7", "SUS2", "SUS4", "DIM", "5"};
    return name[type < 0 || type >= CH_COUNT ? 0 : type];
}

#endif
