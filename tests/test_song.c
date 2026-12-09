// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include "../firmware/song.h"

static song_t chain(int n, const int *slot, const int *reps, int on) {
    song_t s;
    song_defaults(&s);
    for (int i = 0; i < n; i++) { s.e[i][0] = (uint8_t)slot[i]; s.e[i][1] = (uint8_t)reps[i]; }
    s.len = (uint8_t)n; s.on = (uint8_t)on;
    return s;
}
static void plays_in_order_with_repeats_and_loops(void) {
    const int slot[] = {3, 5, 9}, reps[] = {2, 1, 3};
    const song_t s = chain(3, slot, reps, 1);
    songplay_t p; int out, got[20], n = 0;
    assert(songplay_begin(&p, &s, 0xFFFF) == 3);
    got[n++] = 3;
    for (int bar = 0; bar < 14; bar++) {                  // the first bar was entry 0
        if (songplay_bar(&p, &s, 0xFFFF, &out)) got[n++] = out; else got[n++] = -1;   // -1: the same pattern goes on
    }
    /* 3 (x2), 5 (x1), 9 (x3), then round again: 3 3 5 9 9 9 3 3 5 9 9 9 ... */
    const int want[] = {3, -1, 5, 9, -1, -1, 3, -1, 5, 9, -1, -1, 3, -1, 5};
    for (int i = 0; i < 15; i++) assert(got[i] == want[i]);
}
static void empty_slots_and_off_are_skipped(void) {
    const int slot[] = {1, 2, 3}, reps[] = {1, 1, 1};
    song_t s = chain(3, slot, reps, 1);
    songplay_t p; int out;
    assert(songplay_begin(&p, &s, 0x0005) == 1);          /* slots 1 and 3 are in the bank */
    assert(songplay_bar(&p, &s, 0x0005, &out) == 1 && out == 3);
    assert(songplay_bar(&p, &s, 0x0005, &out) == 1 && out == 1);
    assert(songplay_begin(&p, &s, 0) == 0);               /* nothing in the bank */
    s.on = 0;
    assert(songplay_begin(&p, &s, 0xFFFF) == 0);          /* song off */
}
static void one_entry_loops_on_itself_and_keeps_going(void) {
    const int slot[] = {4}, reps[] = {1};
    const song_t s = chain(1, slot, reps, 1);
    songplay_t p; int out = 0;
    assert(songplay_begin(&p, &s, 0xFFFF) == 4);
    assert(songplay_bar(&p, &s, 0xFFFF, &out) == 1 && out == 4);   /* its own pattern again (from the bank): the edits of the last round go */
}
static void editing(void) {
    song_t s; song_defaults(&s);
    assert(song_turn_slot(&s, 0, 1) && s.len == 1 && s.e[0][0] == 1 && s.e[0][1] == 1);   /* turning the empty place up adds an entry */
    assert(!song_turn_slot(&s, 0, -1) || s.e[0][0] == 0);
    for (int i = 0; i < 30; i++) song_turn_slot(&s, 0, 1);
    assert(s.e[0][0] == SONG_SLOTS && SONG_SLOTS == 21);  /* stops at 21: 16 bank places and the 5 demo patterns */
    assert(!song_turn_reps(&s, 0, -1) && song_turn_reps(&s, 0, 1) && s.e[0][1] == 2);
    for (int i = 0; i < 20; i++) song_turn_reps(&s, 0, 1);
    assert(s.e[0][1] == SONG_REPS_MAX);
    assert(!song_turn_slot(&s, 5, 1) && !song_turn_reps(&s, 3, 1));    /* only an entry or the place after the last */
    assert(song_insert(&s, 0) && s.len == 2 && s.e[1][0] == s.e[0][0]);
    assert(song_delete(&s, 0) && s.len == 1 && !song_delete(&s, 4));
    while (s.len < SONG_MAX) assert(song_insert(&s, 0));
    assert(!song_insert(&s, 0) && !song_turn_slot(&s, SONG_MAX, 1));
    assert(song_delete(&s, 0) && s.len == SONG_MAX - 1);
}
static void clamp_keeps_a_damaged_record_in_range(void) {
    song_t s; song_defaults(&s);
    s.on = 7; s.len = 200; s.e[0][0] = 99; s.e[0][1] = 0; s.e[1][1] = 200;
    song_clamp(&s);
    assert(s.on == 1 && s.len == SONG_MAX && s.e[0][0] == 0 && s.e[0][1] == 1 && s.e[1][1] == SONG_REPS_MAX);
}
static void the_demo_patterns_need_no_bank(void) {
    const int slot[] = {17, 21, 5}, reps[] = {1, 1, 1};
    song_t s = chain(3, slot, reps, 1);
    songplay_t p; int out;
    assert(songplay_begin(&p, &s, 0) == 17);              /* an empty bank: the demo ones play, the bank place 5 is passed over */
    assert(songplay_bar(&p, &s, 0, &out) == 1 && out == 21);
    assert(songplay_bar(&p, &s, 0, &out) == 1 && out == 17);
    s.e[0][0] = 22;
    song_clamp(&s);
    assert(s.e[0][0] == 0);                               /* past the demo patterns: none */
}
static void a_chain_with_nothing_playable_never_loops_forever(void) {
    song_t s; song_defaults(&s); s.on = 1;
    assert(song_next(&s, -1, 0xFFFF) == -1);              /* an empty chain */
    const int slot[] = {2, 0}, reps[] = {1, 1};
    s = chain(2, slot, reps, 1);
    assert(song_next(&s, -1, 0xFFFF) == 0 && song_next(&s, 0, 0xFFFF) == 0);    /* the entry with no pattern is passed over */
}
int main(void) {
    plays_in_order_with_repeats_and_loops();
    empty_slots_and_off_are_skipped();
    one_entry_loops_on_itself_and_keeps_going();
    editing();
    clamp_keeps_a_damaged_record_in_range();
    the_demo_patterns_need_no_bank();
    a_chain_with_nothing_playable_never_loops_forever();
    puts("song: ok");
    return 0;
}
