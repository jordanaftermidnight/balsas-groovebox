// SPDX-License-Identifier: GPL-3.0-or-later
// One step of undo for the pattern: what was there before a load, init or clear; a second press brings it back.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/patundo.h"

static sq_pattern_t now;
static uint8_t scratch[PP_MAX];
static pu_t u;
static void mark(sq_pattern_t *p, int note) { sq_clear(p); p->synth[0][3].count = 1; p->synth[0][3].note[0] = (uint8_t)note; }

static void nothing_to_undo_at_first(void) {
    memset(&u, 0, sizeof u); mark(&now, 60);
    assert(!pu_swap(&u, &now, scratch) && now.synth[0][3].note[0] == 60);
}
static void keep_then_swap_gives_the_old_pattern_and_swap_again_the_new(void) {
    memset(&u, 0, sizeof u);
    mark(&now, 60);
    assert(pu_keep(&u, &now));
    mark(&now, 72);                                              // the load
    assert(pu_swap(&u, &now, scratch) && now.synth[0][3].note[0] == 60);       // undo
    assert(pu_swap(&u, &now, scratch) && now.synth[0][3].note[0] == 72);       // redo
    assert(pu_swap(&u, &now, scratch) && now.synth[0][3].note[0] == 60);
}
static void a_pattern_too_full_to_keep_leaves_no_step(void) {
    memset(&u, 0, sizeof u);
    sq_clear(&now);
    for (int t = 0; t < SQ_TRACKS; t++) now.length[t] = 64;
    for (int t = 0; t < SQ_SYNTHS; t++)
        for (int s = 0; s < 64; s++) {
            sq_step_t *x = &now.synth[t][s];
            x->count = 4; x->velocity = 50; x->length = 30; x->nudge = -3; x->chance = 60; x->ratchet = 2;
            for (int n = 0; n < 4; n++) { x->note[n] = (uint8_t)(40 + n); x->lock[n].id = (uint8_t)n; x->lock[n].value = 5; }
        }
    assert(!pu_keep(&u, &now) && u.len == 0);
    assert(!pu_swap(&u, &now, scratch));
}
static void a_bad_kept_step_changes_nothing(void) {
    memset(&u, 0, sizeof u); mark(&now, 60);
    u.len = 20; memset(u.data, 0x55, 20);
    assert(!pu_swap(&u, &now, scratch) && now.synth[0][3].note[0] == 60 && u.len == 20);
}
int main(void) {
    nothing_to_undo_at_first(); keep_then_swap_gives_the_old_pattern_and_swap_again_the_new();
    a_pattern_too_full_to_keep_leaves_no_step(); a_bad_kept_step_changes_nothing();
    puts("patundo: ok");
    return 0;
}
