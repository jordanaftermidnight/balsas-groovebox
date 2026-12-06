// SPDX-License-Identifier: GPL-3.0-or-later
// Recording: where a played note, a drum hit or a knob move lands in the pattern.
#include <assert.h>
#include <stdio.h>
#include "../firmware/seqrec.h"

static sq_pattern_t pat;
static seqrec_t rec;
static void fresh(int free) { sq_clear(&pat); rec.cursor = 0; rec.armed = 1; rec.step_mode = 0; rec.mode = (uint8_t)free; }

static void snap_rounds_to_the_nearest_step(void) {
    fresh(0);
    sr_note(&rec, &pat, 0, 11, 60, 100); assert(pat.synth[0][0].count == 1 && pat.synth[0][0].note[0] == 60 && pat.synth[0][0].nudge == 0);
    sr_note(&rec, &pat, 1, 13, 62, 90); assert(pat.synth[1][1].count == 1 && pat.synth[1][1].velocity == 90 && pat.synth[1][0].count == 0);
    sr_hit(&rec, &pat, 3, 13, 80); assert(pat.drum[1][3].velocity == 80 && pat.drum[0][3].velocity == 0 && pat.drum[1][3].nudge == 0);
}
static void snap_wraps_at_the_loop_end(void) {
    fresh(0);
    sr_note(&rec, &pat, 0, 381, 60, 100);
    assert(pat.synth[0][0].count == 1 && pat.synth[0][15].count == 0);
    pat.length[0] = 4;
    sr_note(&rec, &pat, 0, 95, 61, 100);                         // 4 steps: the loop is 96 ticks
    assert(pat.synth[0][0].note[0] == 61);
}
static void free_keeps_the_timing_as_nudge(void) {
    fresh(1);
    sr_note(&rec, &pat, 0, 30, 60, 100); assert(pat.synth[0][1].nudge == 6);
    sr_note(&rec, &pat, 1, 20, 60, 100); assert(pat.synth[1][1].nudge == -4);
    sr_note(&rec, &pat, 2, 12, 60, 100); assert(pat.synth[2][1].nudge == -11 && pat.synth[2][1].count == 1);
    sr_note(&rec, &pat, 3, 11, 60, 100); assert(pat.synth[3][0].nudge == 11);
    sr_hit(&rec, &pat, 0, 26, 90); assert(pat.drum[1][0].nudge == 2);
}
static void free_at_the_wrap_is_a_negative_nudge_on_step_zero(void) {
    fresh(1);
    sr_note(&rec, &pat, 0, 381, 60, 100);
    assert(pat.synth[0][0].count == 1 && pat.synth[0][0].nudge == -3);
}
static void recording_over_a_note_replaces_it_and_keeps_detail(void) {
    fresh(0);
    sq_step_t *x = &pat.synth[2][4];
    x->count = 3; x->note[0] = 50; x->note[1] = 54; x->note[2] = 57; x->chance = 40; x->ratchet = 3; x->lock[0].id = 2; x->lock[0].value = 9;
    sr_note(&rec, &pat, 2, 96, 70, 111);
    assert(x->count == 1 && x->note[0] == 70 && x->velocity == 111 && x->chance == 40 && x->ratchet == 3 && x->lock[0].id == 2);
}
static void step_record_writes_advances_and_wraps(void) {
    fresh(0);
    pat.length[0] = 3;
    assert(sr_step_note(&rec, &pat, 0, 60) == 0 && sr_step_note(&rec, &pat, 0, 62) == 1 && sr_step_note(&rec, &pat, 0, 64) == 2);
    assert(rec.cursor == 0 && sr_step_note(&rec, &pat, 0, 65) == 0 && pat.synth[0][0].note[0] == 65);
    assert(pat.synth[0][1].note[0] == 62 && pat.synth[0][1].velocity == 100);
    fresh(0);
    sr_hit_step(&rec, &pat, 2, 90); sr_hit_step(&rec, &pat, 2, 91);
    assert(pat.drum[0][2].velocity == 90 && pat.drum[1][2].velocity == 91 && rec.cursor == 2);
}
static void rest_advances_without_writing(void) {
    fresh(0);
    sr_rest(&rec, &pat, 0); assert(rec.cursor == 1 && pat.synth[0][0].count == 0);
    sr_step_note(&rec, &pat, 0, 60); assert(pat.synth[0][1].count == 1 && pat.synth[0][0].count == 0);
}
static void a_lane_shorter_than_the_cursor_wraps_it(void) {
    fresh(0);
    rec.cursor = 12; pat.length[1] = 5;
    assert(sr_step_note(&rec, &pat, 1, 60) == 2 && pat.synth[1][2].count == 1);   // 12 mod 5
    pat.length[1] = 0;                                                            // lane off: nothing, no crash
    assert(sr_step_note(&rec, &pat, 1, 60) == -1);
    sr_note(&rec, &pat, 1, 5, 60, 100); sr_rest(&rec, &pat, 1);
}
static void motion_lock_goes_on_the_nearest_step_with_a_note(void) {
    fresh(0);
    pat.synth[0][3].count = 1;
    assert(sr_lock(&pat, 0, 3 * 24 + 4, 2, 77) == 1);
    assert(pat.synth[0][3].lock[0].id == 2 && pat.synth[0][3].lock[0].value == 77);
    assert(sr_lock(&pat, 0, 0, 2, 80) == 1 && pat.synth[0][3].lock[0].value == 80 && pat.synth[0][3].lock[1].id == SQ_NONE);   // replaces
    pat.drum[5][2].velocity = 90;
    assert(sr_lock(&pat, SQ_DRUMS + 2, 5 * 24, 1, 33) == 1 && pat.drum[5][2].lock[0].id == 1 && pat.drum[5][2].lock[0].value == 33);
}
static void motion_lock_refused_on_an_empty_lane_or_full_slots(void) {
    fresh(0);
    assert(sr_lock(&pat, 0, 10, 1, 1) == 0 && sr_lock(&pat, SQ_DRUMS + 1, 10, 1, 1) == 0);
    pat.synth[0][0].count = 1;
    for (int id = 0; id < 4; id++) assert(sr_lock(&pat, 0, 0, id, 5) == 1);
    assert(sr_lock(&pat, 0, 0, 9, 5) == 0 && sr_lock(&pat, 0, 0, 2, 6) == 1);
    pat.drum[0][0].velocity = 1;
    assert(sr_lock(&pat, SQ_DRUMS, 0, 0, 5) == 1 && sr_lock(&pat, SQ_DRUMS, 0, 1, 5) == 1 && sr_lock(&pat, SQ_DRUMS, 0, 2, 5) == 0);
    assert(sr_lock(&pat, 99, 0, 1, 1) == 0 && sr_lock(&pat, 0, 0, 255, 1) == 0 && sr_lock(&pat, -1, 0, 1, 1) == 0);
}
static void a_recorded_note_remembers_its_step_and_takes_its_length_from_the_key(void) {
    fresh(0);
    assert(sr_note(&rec, &pat, 1, 50, 60, 100) == 2);              // the nearest step: 2 (tick 50 is 2.08 steps in)
    assert(sr_length(&pat, 1, 2, 30) == 1 && pat.synth[1][2].length == 30);
    assert(sr_length(&pat, 1, 2, 0) == 1 && pat.synth[1][2].length == 1);          // at least one tick
    assert(sr_length(&pat, 1, 2, 5000) == 1 && pat.synth[1][2].length == 192);     // and no more than the step detail allows
    assert(sr_length(&pat, 1, 7, 30) == 0 && pat.synth[1][7].length == 12);        // an empty step takes none
    assert(sr_length(&pat, 1, -1, 30) == 0 && sr_length(&pat, 9, 2, 30) == 0 && sr_length(&pat, 1, 99, 30) == 0);
    pat.length[1] = 2;
    assert(sr_length(&pat, 1, 2, 30) == 0);                        // the lane was shortened meanwhile
    sr_hit(&rec, &pat, 0, 0, 90);                                  // a drum hit has no length
    pat.length[0] = 0; assert(sr_note(&rec, &pat, 0, 5, 60, 100) == -1);
}
static void snapping_to_a_coarser_grid(void) {
    fresh(SR_EIGHTH);                                              // 1/8: every second step
    sr_note(&rec, &pat, 0, 30, 60, 100); assert(pat.synth[0][2].count == 1 && pat.synth[0][1].count == 0 && pat.synth[0][2].nudge == 0);
    sr_note(&rec, &pat, 1, 20, 60, 100); assert(pat.synth[1][0].count == 1);
    sr_hit(&rec, &pat, 2, 70, 90); assert(pat.drum[2][2].velocity == 90 || pat.drum[4][2].velocity == 90);
    fresh(SR_QUARTER);                                             // 1/4: every fourth
    sr_note(&rec, &pat, 0, 30, 60, 100); assert(pat.synth[0][0].count == 1);
    sr_note(&rec, &pat, 1, 60, 60, 100); assert(pat.synth[1][4].count == 1);
    sr_note(&rec, &pat, 2, 380, 60, 100); assert(pat.synth[2][0].count == 1);                // the loop end wraps to the start
    pat.length[3] = 6;
    sr_note(&rec, &pat, 3, 130, 60, 100); assert(pat.synth[3][4].count == 1 || pat.synth[3][0].count == 1);   // a loop of 6 steps: never beyond it
    for (int s = 6; s < 64; s++) assert(pat.synth[3][s].count == 0);
}
static void quantize_takes_the_nudge_out(void) {
    fresh(1);
    for (int i = 0; i < 4; i++) { pat.synth[1][i].count = 1; pat.synth[1][i].nudge = (int8_t)(i * 3 - 3); pat.synth[2][i].count = 1; pat.synth[2][i].nudge = 4; }
    assert(sr_quantize(&pat, 1) == 3 && pat.synth[2][0].nudge == 4);        // that lane only; a step that was on time is not counted
    for (int i = 0; i < 4; i++) assert(pat.synth[1][i].nudge == 0 && pat.synth[1][i].count == 1);
    for (int l = 0; l < SQ_LANES; l++) { pat.drum[3][l].velocity = 80; pat.drum[3][l].nudge = (int8_t)(l - 4); pat.drum[4][l].nudge = 5; pat.drum[4][l].velocity = 70; }
    assert(sr_quantize(&pat, SQ_DRUMS) >= 7);
    for (int l = 0; l < SQ_LANES; l++) assert(pat.drum[3][l].nudge == 0 && pat.drum[3][l].velocity == 80 && pat.drum[4][l].nudge == 0);
    assert(sr_quantize(&pat, 99) == 0 && sr_quantize(&pat, -1) == 0);
}
static void the_record_mode_cycles_from_quarter_to_free_and_stops_at_the_ends(void) {
    seqrec_t r = {0, 1, 0, SR_SIXTEENTH};
    assert(sr_mode_turn(&r, -1) == 1 && r.mode == SR_EIGHTH && sr_mode_turn(&r, -1) == 1 && r.mode == SR_QUARTER && sr_mode_turn(&r, -1) == 0);
    assert(sr_mode_turn(&r, 1) == 1 && r.mode == SR_EIGHTH && sr_mode_turn(&r, 1) == 1 && r.mode == SR_SIXTEENTH
           && sr_mode_turn(&r, 1) == 1 && r.mode == SR_FREE && sr_mode_turn(&r, 1) == 0 && r.mode == SR_FREE);
}
static void clear_track_empties_one_lane_and_keeps_its_length(void) {
    fresh(0);
    for (int t = 0; t < 3; t++) { pat.length[t] = 20; for (int s = 0; s < 20; s++) { sq_step_t *x = &pat.synth[t][s]; x->count = 2; x->note[0] = 60; x->velocity = 30; x->ratchet = 3; x->lock[0].id = 1; } }
    pat.swing = 60;
    assert(sr_clear_track(&pat, 1) == 20);
    for (int s = 0; s < 20; s++) assert(pat.synth[1][s].count == 0 && pat.synth[1][s].velocity == 100 && pat.synth[1][s].ratchet == 1 && pat.synth[1][s].lock[0].id == SQ_NONE);
    assert(pat.synth[0][3].count == 2 && pat.synth[2][19].count == 2 && pat.length[1] == 20 && pat.swing == 60);
    assert(sr_clear_track(&pat, 1) == 0);                                  // nothing left
    for (int s = 0; s < 64; s++) for (int l = 0; l < SQ_LANES; l++) { pat.drum[s][l].velocity = 90; pat.drum[s][l].nudge = 3; pat.drum[s][l].lock[1].id = 2; }
    assert(sr_clear_track(&pat, SQ_DRUMS) == 64 * SQ_LANES);
    for (int s = 0; s < 64; s++) for (int l = 0; l < SQ_LANES; l++) assert(!pat.drum[s][l].velocity && !pat.drum[s][l].nudge && pat.drum[s][l].lock[1].id == SQ_NONE && pat.drum[s][l].chance == 100);
    assert(sr_clear_track(&pat, 99) == 0 && sr_clear_track(&pat, -1) == 0);
}
int main(void) {
    clear_track_empties_one_lane_and_keeps_its_length();
    snapping_to_a_coarser_grid(); quantize_takes_the_nudge_out(); the_record_mode_cycles_from_quarter_to_free_and_stops_at_the_ends();
    a_recorded_note_remembers_its_step_and_takes_its_length_from_the_key();
    snap_rounds_to_the_nearest_step(); snap_wraps_at_the_loop_end(); free_keeps_the_timing_as_nudge();
    free_at_the_wrap_is_a_negative_nudge_on_step_zero(); recording_over_a_note_replaces_it_and_keeps_detail();
    step_record_writes_advances_and_wraps(); rest_advances_without_writing(); a_lane_shorter_than_the_cursor_wraps_it();
    motion_lock_goes_on_the_nearest_step_with_a_note(); motion_lock_refused_on_an_empty_lane_or_full_slots();
    puts("seqrec: ok");
    return 0;
}
