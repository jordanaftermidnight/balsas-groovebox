// SPDX-License-Identifier: GPL-3.0-or-later
// 4-bit IMA ADPCM decoder (the published step and index tables). Two samples a byte, low nibble first.
#ifndef GB_ADPCM_H
#define GB_ADPCM_H
#include <stdint.h>

typedef struct { int32_t pred; int idx; } adpcm_t;     // start both at 0

static inline int16_t adpcm_step(adpcm_t *s, unsigned nibble) {
    static const int16_t step[89] = {
        7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
        118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
        1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
        6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
        32767};
    static const int8_t move[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    const int32_t st = step[s->idx];
    int32_t delta = st >> 3;
    if (nibble & 4u) delta += st;
    if (nibble & 2u) delta += st >> 1;
    if (nibble & 1u) delta += st >> 2;
    s->pred += (nibble & 8u) ? -delta : delta;
    if (s->pred > 32767) s->pred = 32767;
    if (s->pred < -32768) s->pred = -32768;
    s->idx += move[nibble & 7u];
    if (s->idx < 0) s->idx = 0;
    if (s->idx > 88) s->idx = 88;
    return (int16_t)s->pred;
}

#endif
