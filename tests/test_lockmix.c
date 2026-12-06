// SPDX-License-Identifier: GPL-3.0-or-later
// Locks in force: what the sound gets while a step's setting holds.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/lockmix.h"

static void lock_replaces_only_the_locked_id(void) {
    lockmix_t m = {{0}}; lm_clear(&m);
    uint8_t base[25], out[25];
    for (int i = 0; i < 25; i++) base[i] = (uint8_t)i;
    lm_lock(&m, 1, 3, 99);
    lm_values(&m, 1, base, out, 25);
    for (int i = 0; i < 25; i++) assert(out[i] == (i == 3 ? 99 : i));
    lm_values(&m, 0, base, out, 25);                              // another lane is untouched
    assert(!memcmp(out, base, 25));
}
static void unlock_returns_the_base(void) {
    lockmix_t m = {{0}}; lm_clear(&m);
    uint8_t base[25] = {0}, out[25];
    base[3] = 7;
    lm_lock(&m, 2, 3, 99); lm_unlock(&m, 2, 3);
    lm_values(&m, 2, base, out, 25);
    assert(out[3] == 7);
}
static void two_locks_one_slice_one_dirty_flag(void) {
    lockmix_t m = {{0}}; lm_clear(&m); lm_take(&m, 0);
    assert(!lm_dirty(&m, 0));
    lm_lock(&m, 0, 1, 5); lm_lock(&m, 0, 2, 6); lm_unlock(&m, 0, 1);
    assert(lm_dirty(&m, 0) && !lm_dirty(&m, 1));
    lm_take(&m, 0);
    assert(!lm_dirty(&m, 0));
}
static void clear_unlocks_everything_and_marks_the_lanes(void) {
    lockmix_t m = {{0}}; lm_clear(&m);
    lm_lock(&m, 4, 1, 5); lm_lock(&m, 12, 2, 6);
    for (int l = 0; l < LM_LANES; l++) lm_take(&m, l);
    lm_clear(&m);
    assert(lm_dirty(&m, 4) && lm_dirty(&m, 12) && !lm_dirty(&m, 3));   // only lanes that had a lock need a new sound
    uint8_t base[25] = {0}, out[25];
    lm_values(&m, 4, base, out, 25);
    assert(!memcmp(out, base, 25));
}
static void base_change_while_locked_keeps_the_lock(void) {
    lockmix_t m = {{0}}; lm_clear(&m);
    uint8_t base[25] = {0}, out[25];
    lm_lock(&m, 0, 4, 50);
    base[4] = 10; base[5] = 20;
    lm_values(&m, 0, base, out, 25);
    assert(out[4] == 50 && out[5] == 20);
}
static void junk_is_ignored(void) {
    lockmix_t m = {{0}}; lm_clear(&m);
    lm_lock(&m, -1, 1, 1); lm_lock(&m, LM_LANES, 1, 1); lm_lock(&m, 0, 200, 1); lm_unlock(&m, 99, 1);
    assert(!lm_dirty(&m, 99) && !lm_dirty(&m, -1));
    uint8_t base[25] = {0}, out[25];
    lm_values(&m, 0, base, out, 25);
    assert(!memcmp(out, base, 25));
}
static void a_lock_that_changes_nothing_is_not_dirty(void) {
    lockmix_t m = {{0}}; lm_clear(&m);
    lm_unlock(&m, 3, 5); assert(!lm_dirty(&m, 3));                 // nothing was locked
    lm_lock(&m, 3, 5, 40); assert(lm_dirty(&m, 3)); lm_take(&m, 3);
    lm_lock(&m, 3, 5, 40); assert(!lm_dirty(&m, 3));               // the same value again
    lm_lock(&m, 3, 5, 41); assert(lm_dirty(&m, 3)); lm_take(&m, 3);
    lm_unlock(&m, 3, 5); assert(lm_dirty(&m, 3));
}
static void a_few_lanes_are_served_at_a_time(void) {
    lockmix_t m = {{0}}; lm_clear(&m);
    for (int l = 0; l < LM_LANES; l++) lm_lock(&m, l, 1, 9);
    int seen[LM_LANES] = {0}, rounds = 0, at = 0;
    while (m.dirty) {
        const int served = lm_next(&m, &at, 4, seen);
        assert(served >= 1 && served <= 4 && ++rounds <= 4);
    }
    assert(rounds == 4);
    for (int l = 0; l < LM_LANES; l++) assert(seen[l] == 1);       // each lane once
    int none[LM_LANES] = {0}; assert(lm_next(&m, &at, 4, none) == 0);
}
int main(void) {
    a_lock_that_changes_nothing_is_not_dirty(); a_few_lanes_are_served_at_a_time();
    lock_replaces_only_the_locked_id(); unlock_returns_the_base(); two_locks_one_slice_one_dirty_flag();
    clear_unlocks_everything_and_marks_the_lanes(); base_change_while_locked_keeps_the_lock(); junk_is_ignored();
    puts("lockmix: ok");
    return 0;
}
