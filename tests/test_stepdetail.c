// SPDX-License-Identifier: GPL-3.0-or-later
// Shaping one step: velocity, length, chance, ratchet, nudge, locks.
#include <assert.h>
#include <stdio.h>
#include "../firmware/stepdetail.h"

static void velocity_length_chance_clamp(void) {
    sq_pattern_t p; sq_clear(&p);
    sq_step_t *x = &p.synth[0][0];
    sq_hit_t *h = &p.drum[0][0];
    sd_step_adjust(x, SD_VELOCITY, 100); assert(x->velocity == 127);
    sd_step_adjust(x, SD_VELOCITY, -100); assert(x->velocity == 1);
    sd_step_adjust(x, SD_LENGTH, 500); assert(x->length == 192);
    sd_step_adjust(x, SD_LENGTH, -500); assert(x->length == 1);
    sd_step_adjust(x, SD_CHANCE, 100); assert(x->chance == 100);
    sd_step_adjust(x, SD_CHANCE, -100); assert(x->chance == 0);
    h->velocity = 100;
    sd_hit_adjust(h, SD_VELOCITY, -100); assert(h->velocity == 1);   // never off
    sd_hit_adjust(h, SD_VELOCITY, 100); assert(h->velocity == 127);
    sd_hit_adjust(h, SD_LENGTH, 5); assert(h->velocity == 127);      // a hit has no length
}
static void ratchet_and_nudge_range(void) {
    sq_pattern_t p; sq_clear(&p);
    sq_step_t *x = &p.synth[0][0];
    sd_step_adjust(x, SD_RATCHET, 9); assert(x->ratchet == 4);
    sd_step_adjust(x, SD_RATCHET, -9); assert(x->ratchet == 1);
    sd_step_adjust(x, SD_NUDGE, 99); assert(x->nudge == 11);
    sd_step_adjust(x, SD_NUDGE, -99); assert(x->nudge == -11);
    sd_hit_adjust(&p.drum[0][0], SD_NUDGE, 99); assert(p.drum[0][0].nudge == 11);
    sd_hit_adjust(&p.drum[0][0], SD_RATCHET, 99); assert(p.drum[0][0].ratchet == 4);
}
static void lock_adds_then_moves(void) {
    sq_lock_t l[SQ_LOCKS];
    for (int i = 0; i < SQ_LOCKS; i++) l[i].id = SQ_NONE;
    assert(sd_lock_set(l, SQ_LOCKS, 2, 90, 2, 0, 127, 4));
    assert(l[0].id == 2 && l[0].value == 98);
    assert(sd_lock_set(l, SQ_LOCKS, 2, 90, -1, 0, 127, 4));
    assert(l[0].value == 94 && l[1].id == SQ_NONE);
    assert(!sd_lock_set(l, SQ_LOCKS, SQ_NONE, 0, 1, 0, 127, 4));
}
static void lock_full_refuses_a_fifth(void) {
    sq_lock_t l[SQ_LOCKS];
    for (int i = 0; i < SQ_LOCKS; i++) l[i].id = SQ_NONE;
    for (int id = 0; id < 4; id++) assert(sd_lock_set(l, SQ_LOCKS, id, 10, 1, 0, 127, 1));
    assert(!sd_lock_set(l, SQ_LOCKS, 7, 10, 1, 0, 127, 1));
    assert(sd_lock_set(l, SQ_LOCKS, 3, 10, 1, 0, 127, 1) && l[3].value == 12);
    sq_lock_t h[SQ_HIT_LOCKS] = {{SQ_NONE, 0}, {SQ_NONE, 0}};
    assert(sd_lock_set(h, 2, 0, 5, 1, 0, 127, 1) && sd_lock_set(h, 2, 1, 5, 1, 0, 127, 1) && !sd_lock_set(h, 2, 2, 5, 1, 0, 127, 1));
}
static void lock_clear_and_reset(void) {
    sq_pattern_t p; sq_clear(&p);
    sq_step_t *x = &p.synth[0][0];
    x->count = 1; x->note[0] = 64; x->velocity = 20; x->ratchet = 3; x->nudge = -4; x->chance = 10; x->length = 50;
    sd_lock_set(x->lock, SQ_LOCKS, 1, 1, 1, 0, 127, 1);
    sd_step_reset(x);
    assert(x->count == 1 && x->note[0] == 64 && x->velocity == 100 && x->length == 12 && x->chance == 100 && x->ratchet == 1 && x->nudge == 0);
    for (int i = 0; i < SQ_LOCKS; i++) assert(x->lock[i].id == SQ_NONE);
    sq_hit_t *h = &p.drum[0][0]; h->velocity = 33; h->ratchet = 2;
    sd_lock_set(h->lock, 2, 1, 1, 1, 0, 127, 1);
    sd_hit_reset(h);
    assert(h->velocity == 100 && h->ratchet == 1 && h->lock[0].id == SQ_NONE);
    sd_locks_clear(x->lock, SQ_LOCKS);
}
int main(void) {
    velocity_length_chance_clamp(); ratchet_and_nudge_range(); lock_adds_then_moves(); lock_full_refuses_a_fifth(); lock_clear_and_reset();
    puts("stepdetail: ok");
    return 0;
}
