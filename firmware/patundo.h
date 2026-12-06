// SPDX-License-Identifier: GPL-3.0-or-later
// One step of undo for the pattern, kept packed: before a load, init or clear the pattern is kept; pu_swap puts it back
// and keeps what it replaced, so a second press redoes. Separate from the setup's four steps (undo.h). No hardware
// access, no C library.
#ifndef PATUNDO_H
#define PATUNDO_H
#include "patpack.h"

typedef struct { uint8_t data[PP_MAX]; int len; } pu_t;           // len 0: nothing kept

// 1 = kept. A pattern too full to pack leaves no step.
static int pu_keep(pu_t *u, const sq_pattern_t *now) {
    const int n = pp_pack(now, u->data, PP_MAX);
    u->len = n > 0 ? n : 0;
    return n > 0;
}

// The second half of pu_swap, for a caller that packed `now` into scratch (n bytes) before it stopped the interrupts.
static int pu_swap_packed(pu_t *u, sq_pattern_t *now, uint8_t *scratch, int n) {
    int i;
    if (u->len <= 0 || n <= 0)
        return 0;
    if (!pp_unpack(now, u->data, u->len)) {
        pp_unpack(now, scratch, n);                   // put it back as it was
        return 0;
    }
    for (i = 0; i < n; i++)
        u->data[i] = scratch[i];
    u->len = n;
    return 1;
}

// 1 = swapped. scratch holds PP_MAX bytes of the caller's. On any failure nothing changes.
static int pu_swap(pu_t *u, sq_pattern_t *now, uint8_t *scratch) {
    return u->len > 0 ? pu_swap_packed(u, now, scratch, pp_pack(now, scratch, PP_MAX)) : 0;
}

#endif
