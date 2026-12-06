// SPDX-License-Identifier: GPL-3.0-or-later
// The step view's keys: tapping steps, holding a step and playing a key, drum lanes, pages.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/stepedit.h"

static sq_pattern_t pat;
static stepedit_t se;
static void fresh(void) { sq_clear(&pat); se_init(&se); }
static void tap(int track, int key, int note) { se_key_down(&se, &pat, track, key, note); se_key_up(&se, &pat, track, key); }
// white keys in order: F G A B C D E F G A B C D E F G = keys 0 2 4 6 7 9 11 12 14 16 18 19 21 23 24 26; black 1 3 5 8 10 13 15 17 20 22
static const int WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const int BLACK[10] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22};
#define STEPKEY(i) WHITE[i]

static void keys_map_to_steps_and_lanes(void) {
    for (int i = 0; i < 16; i++) assert(se_step_of_key(WHITE[i]) == i);
    for (int i = 0; i < 10; i++) assert(se_step_of_key(BLACK[i]) == -1 && se_lane_of_key(BLACK[i]) == (i < 8 ? i : -1));
    for (int i = 0; i < 16; i++) assert(se_lane_of_key(WHITE[i]) == -1);
    assert(se_step_of_key(-1) == -1 && se_step_of_key(27) == -1 && se_lane_of_key(99) == -1);
}
static void tap_toggles_a_step_on_and_off(void) {
    fresh();
    tap(0, STEPKEY(3), 40);
    assert(pat.synth[0][3].count == 1 && pat.synth[0][3].note[0] == 60 && pat.synth[0][3].velocity == 100);   // last note: 60
    assert(se_lights(&se, &pat, 0) == (1u << 3) && se.held == 0);
    tap(0, STEPKEY(3), 40);
    assert(pat.synth[0][3].count == 0 && se_lights(&se, &pat, 0) == 0);
    assert(pat.synth[1][3].count == 0);                                         // another lane untouched
}
static void hold_a_step_and_play_a_key_sets_the_note(void) {
    fresh();
    se_key_down(&se, &pat, 0, STEPKEY(5), 0);
    se_key_down(&se, &pat, 0, BLACK[2], 47);
    assert(pat.synth[0][5].count == 1 && pat.synth[0][5].note[0] == 47);
    se_key_up(&se, &pat, 0, BLACK[2]);
    se_key_up(&se, &pat, 0, STEPKEY(5));
    assert(pat.synth[0][5].count == 1 && se.held == 0);                         // the release toggles nothing
    se_key_down(&se, &pat, 0, STEPKEY(5), 0); se_key_down(&se, &pat, 0, WHITE[9], 52);   // a white key too is a note
    se_key_up(&se, &pat, 0, WHITE[9]); se_key_up(&se, &pat, 0, STEPKEY(5));
    assert(pat.synth[0][5].note[0] == 52 && pat.synth[0][9].count == 0);
    tap(0, STEPKEY(6), 0);
    assert(pat.synth[0][6].note[0] == 52);                                      // the last note follows
    assert(pat.synth[1][6].count == 0 && se.last_note[1] == 60);
}
static void chord_notes_on_part_4(void) {
    fresh();
    se_key_down(&se, &pat, 2, STEPKEY(0), 0);
    const int n[6] = {60, 64, 67, 71, 72, 60};
    for (int i = 0; i < 4; i++) { se_key_down(&se, &pat, 2, BLACK[i], n[i]); se_key_up(&se, &pat, 2, BLACK[i]); }
    assert(pat.synth[2][0].count == 4);
    se_key_down(&se, &pat, 2, BLACK[4], 72);                                    // a fifth: refused
    assert(pat.synth[2][0].count == 4 && pat.synth[2][0].note[3] == 71);
    se_key_up(&se, &pat, 2, BLACK[4]);
    se_key_down(&se, &pat, 2, BLACK[5], 64);                                    // a note already there: removed
    assert(pat.synth[2][0].count == 3 && pat.synth[2][0].note[0] == 60 && pat.synth[2][0].note[1] == 67);
    se_key_up(&se, &pat, 2, BLACK[5]);
    for (int i = 0; i < 6; i++) { se_key_down(&se, &pat, 2, BLACK[0], 60); se_key_up(&se, &pat, 2, BLACK[0]); }
    assert(pat.synth[2][0].count >= 1);                                         // never below one
    se_key_up(&se, &pat, 2, STEPKEY(0));
    se_key_down(&se, &pat, 0, STEPKEY(1), 0); se_key_down(&se, &pat, 0, BLACK[0], 50); se_key_down(&se, &pat, 0, BLACK[1], 55);
    assert(pat.synth[0][1].count == 1 && pat.synth[0][1].note[0] == 55);        // other parts: the last key wins
}
static void drum_lanes(void) {
    fresh();
    se_key_down(&se, &pat, SQ_DRUMS, BLACK[2], 0); se_key_up(&se, &pat, SQ_DRUMS, BLACK[2]);
    assert(se.lane == 2);
    tap(SQ_DRUMS, STEPKEY(4), 0);
    assert(pat.drum[4][2].velocity == 100 && pat.drum[4][0].velocity == 0 && se_lights(&se, &pat, SQ_DRUMS) == (1u << 4));
    tap(SQ_DRUMS, BLACK[0], 0);                                                  // another lane: its own steps
    assert(se.lane == 0 && se_lights(&se, &pat, SQ_DRUMS) == 0);
    tap(SQ_DRUMS, STEPKEY(1), 0);
    assert(pat.drum[1][0].velocity == 100 && pat.drum[4][2].velocity == 100);
    tap(SQ_DRUMS, STEPKEY(1), 0);
    assert(pat.drum[1][0].velocity == 0);
    tap(SQ_DRUMS, BLACK[8], 0);                                                  // no lane there
    assert(se.lane == 0);
    se_key_down(&se, &pat, SQ_DRUMS, STEPKEY(7), 0); se_key_down(&se, &pat, SQ_DRUMS, STEPKEY(8), 0);   // two held
    assert(se.held == ((1u << 7) | (1u << 8)));
    se_key_up(&se, &pat, SQ_DRUMS, STEPKEY(7)); se_key_up(&se, &pat, SQ_DRUMS, STEPKEY(8));
    assert(pat.drum[7][0].velocity == 100 && pat.drum[8][0].velocity == 100 && !se.held);
}
static void pages_and_lengths(void) {
    fresh();
    pat.length[0] = 40;
    se_page(&se, 1, 40); assert(se.page == 1);
    tap(0, STEPKEY(2), 0);
    assert(pat.synth[0][18].count == 1 && pat.synth[0][2].count == 0 && se_lights(&se, &pat, 0) == (1u << 2));
    se_page(&se, 1, 40); assert(se.page == 2);
    assert(se_lights(&se, &pat, 0) == 0);
    tap(0, STEPKEY(7), 0); tap(0, STEPKEY(8), 0);                                 // steps 39 and 40: 39 is inside, 40 is past
    assert(pat.synth[0][39].count == 1 && pat.synth[0][40].count == 0);
    assert(se_lights(&se, &pat, 0) == (1u << 7));
    se_page(&se, 1, 40); assert(se.page == 2);
    se_page(&se, -9, 40); assert(se.page == 0);
    pat.length[0] = 16; se_page(&se, 1, 16); assert(se.page == 0);
    se_page(&se, 1, 0); assert(se.page == 0);
    se.page = 3; pat.length[0] = 10;                                              // the length was shortened meanwhile
    tap(0, STEPKEY(1), 0);
    assert(se_lights(&se, &pat, 0) == 0);
}
static void a_held_step_lets_go_when_the_page_changes(void) {
    fresh(); pat.length[0] = 40;
    se_key_down(&se, &pat, 0, STEPKEY(0), 0);
    se_page(&se, 1, 40);
    assert(se.held == 0);
    se_key_up(&se, &pat, 0, STEPKEY(0));
    assert(pat.synth[0][0].count == 0 && pat.synth[0][16].count == 0);
}
// every order of pressing and releasing a step and a note key ends the same
static void release_order_any(void) {
    for (int order = 0; order < 2; order++) {
        fresh();
        se_key_down(&se, &pat, 0, STEPKEY(2), 0);
        se_key_down(&se, &pat, 0, BLACK[1], 50);
        if (order) { se_key_up(&se, &pat, 0, STEPKEY(2)); se_key_up(&se, &pat, 0, BLACK[1]); }
        else       { se_key_up(&se, &pat, 0, BLACK[1]); se_key_up(&se, &pat, 0, STEPKEY(2)); }
        assert(pat.synth[0][2].count == 1 && pat.synth[0][2].note[0] == 50 && se.held == 0 && se.acted == 0);
    }
    fresh();                                                                      // a key held from before the step
    se_key_down(&se, &pat, 0, BLACK[3], 55);
    se_key_down(&se, &pat, 0, STEPKEY(4), 0);
    se_key_up(&se, &pat, 0, BLACK[3]);
    se_key_up(&se, &pat, 0, STEPKEY(4));
    assert(pat.synth[0][4].count == 1 && pat.synth[0][4].note[0] == 60);          // a plain tap
    fresh();                                                                      // a release with no press
    se_key_up(&se, &pat, 0, STEPKEY(4));
    assert(!pat.synth[0][4].count && !se.held);
}
static void a_key_with_no_note_sets_nothing(void) {
    fresh();
    se_key_down(&se, &pat, 0, STEPKEY(2), 0);
    se_key_down(&se, &pat, 0, BLACK[1], -1);                                     // FOLD: a black key plays nothing
    se_key_up(&se, &pat, 0, BLACK[1]);
    se_key_up(&se, &pat, 0, STEPKEY(2));
    assert(pat.synth[0][2].count == 1 && pat.synth[0][2].note[0] == 60 && !se.held);   // it was a tap
}
static void junk_keys_do_no_harm(void) {
    fresh();
    for (int t = -3; t < 12; t++)
        for (int k = -3; k < 31; k++) { se_key_down(&se, &pat, t, k, 200); se_key_up(&se, &pat, t, k); }
    se_page(&se, 1000, 64); se_page(&se, -1000, 64);
    se_lights(&se, &pat, 77);
    memset(&pat, 0xFF, sizeof pat);
    for (int k = 0; k < 27; k++) { se_key_down(&se, &pat, 0, k, 60); se_key_down(&se, &pat, SQ_DRUMS, k, 60); se_key_up(&se, &pat, 0, k); }
    se_lights(&se, &pat, 0);
}

static void a_lane_change_under_a_held_step_toggles_nothing(void) {
    fresh();
    se_key_down(&se, &pat, SQ_DRUMS, STEPKEY(3), 0);
    se_key_down(&se, &pat, SQ_DRUMS, BLACK[4], 0);
    assert(se.lane == 4);
    se_key_up(&se, &pat, SQ_DRUMS, BLACK[4]); se_key_up(&se, &pat, SQ_DRUMS, STEPKEY(3));
    assert(pat.drum[3][4].velocity == 0 && pat.drum[3][0].velocity == 0 && !se.held && !se.acted);
}
static void valid_steps(void) {
    fresh(); pat.length[0] = 10; pat.length[SQ_DRUMS] = 40;
    assert(se_valid(&se, &pat, 0) == 0x03FF);
    se_page(&se, 1, 40);
    assert(se_valid(&se, &pat, SQ_DRUMS) == 0xFFFF);
    se_page(&se, 1, 40);
    assert(se_valid(&se, &pat, SQ_DRUMS) == 0x00FF);
    assert(se_valid(&se, &pat, 99) == 0);
}
int main(void) {
    a_lane_change_under_a_held_step_toggles_nothing();
    valid_steps();
    keys_map_to_steps_and_lanes();
    tap_toggles_a_step_on_and_off();
    hold_a_step_and_play_a_key_sets_the_note();
    chord_notes_on_part_4();
    drum_lanes();
    pages_and_lengths();
    a_held_step_lets_go_when_the_page_changes();
    release_order_any();
    a_key_with_no_note_sets_nothing();
    junk_keys_do_no_harm();
    puts("stepedit: ok");
    return 0;
}
