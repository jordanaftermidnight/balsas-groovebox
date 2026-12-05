// SPDX-License-Identifier: GPL-3.0-or-later
// Steps back and forward again: the whole setup, and what a place held.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/undo.h"

static undo_t u;
static step_t out;

// a recognisable step: every byte of its setup and its place's content follows k
static step_t step(int k, int kind, int stored) {
    step_t s;
    memset(&s, 0, sizeof s);
    memset(&s.state, k, sizeof s.state);
    memset(&s.set, k + 1, sizeof s.set);
    memset(&s.sound, k + 2, sizeof s.sound);
    s.kind = (uint8_t)kind;
    s.stored = (uint8_t)stored;
    s.part = (uint8_t)(k % 5);
    s.place = (uint8_t)(k % 8);
    s.used = 1;
    return s;
}
static int holds(const step_t *a, const step_t *b) {
    return !memcmp(&a->state, &b->state, sizeof a->state) && !memcmp(&a->set, &b->set, sizeof a->set)
           && !memcmp(&a->sound, &b->sound, sizeof a->sound) && a->stored == b->stored && a->part == b->part
           && a->place == b->place && a->used == b->used;
}
static void fresh(void) { memset(&u, 0, sizeof u); }

static void two_steps_back_and_forward(void) {
    static step_t a, b, c, b_now, a_now;
    a = step(10, ST_LOAD, 2); b = step(20, ST_KNOBS, 0); c = step(30, ST_KNOBS, 0);
    fresh();
    undo_push(&u, &a);
    undo_push(&u, &b);
    assert(undo_peek(&u, 0) && holds(undo_peek(&u, 0), &b) && !undo_peek(&u, 1));
    assert(undo_take(&u, 0, &c, &out) && holds(&out, &b));          // the instrument was at c
    b_now = b;
    assert(undo_peek(&u, 0)->kind == ST_LOAD && undo_peek(&u, 1)->kind == ST_KNOBS);
    assert(undo_take(&u, 0, &b_now, &out) && holds(&out, &a));
    assert(!undo_peek(&u, 0) && !undo_take(&u, 0, &a, &out));
    assert(undo_peek(&u, 1)->kind == ST_LOAD);                      // redo names the step it takes back
    a_now = a;
    assert(undo_take(&u, 1, &a_now, &out) && holds(&out, &b_now));
    assert(undo_take(&u, 1, &b_now, &out) && holds(&out, &c));
    assert(!undo_take(&u, 1, &c, &out) && undo_peek(&u, 0));
}
// four steps; when full, the oldest knob or PRESETS step goes first, wherever it is
static void kinds(int k0, int k1, int k2, int k3, int incoming) {
    static step_t s;
    const int k[5] = {k0, k1, k2, k3, incoming};
    fresh();
    for (int i = 0; i < 5; i++) { s = step(10 + i, k[i], 0); undo_push(&u, &s); }
}
static int back_is(const int *want, int n) {          // the setups that come back, newest first
    static step_t now;
    now = step(99, 0, 0);
    for (int i = 0; i < n; i++)
        if (!undo_take(&u, 0, &now, &out) || ((const uint8_t *)&out.state)[0] != want[i]) return 0;
    return !undo_take(&u, 0, &now, &out);
}
static void knob_steps_are_dropped_before_big_ones(void) {
    kinds(ST_KNOBS, ST_KNOBS, ST_KNOBS, ST_KNOBS, ST_KNOBS);
    assert(back_is((const int[]){14, 13, 12, 11}, 4));             // all knobs: the oldest goes
    kinds(ST_CLEAR, ST_KNOBS, ST_SOUND, ST_KNOBS, ST_KNOBS);
    assert(back_is((const int[]){14, 13, 12, 10}, 4));             // the CLEAR stays, the oldest knob step goes
    kinds(ST_LOAD, ST_SAVE, ST_INIT, ST_CLEAR, ST_KNOBS);
    assert(back_is((const int[]){13, 12, 11, 10}, 4));             // nothing but big ones: the knob step is not kept
    kinds(ST_LOAD, ST_SAVE, ST_INIT, ST_CLEAR, ST_LOAD);
    assert(back_is((const int[]){14, 13, 12, 11}, 4));             // a newer big one does push the oldest out
    static step_t a;
    kinds(ST_CLEAR, ST_KNOBS, ST_KNOBS, ST_KNOBS, ST_KNOBS);
    for (int i = 0; i < 40; i++) { a = step(50 + i, ST_KNOBS, 0); undo_push(&u, &a); }
    assert(back_is((const int[]){89, 88, 87, 10}, 4));
}
// a knob step that finds no room still ends the way forward
static void a_dropped_knob_step_still_forgets_the_redo(void) {
    static step_t a, now;
    kinds(ST_LOAD, ST_SAVE, ST_INIT, ST_CLEAR, ST_CLEAR);
    now = step(99, 0, 0);
    assert(undo_take(&u, 0, &now, &out) && undo_peek(&u, 1));
    a = step(60, ST_LOAD, 0); undo_push(&u, &a);
    assert(!undo_peek(&u, 1));
    assert(undo_take(&u, 0, &now, &out) && undo_peek(&u, 1));
    a = step(61, ST_KNOBS, 0); undo_push(&u, &a);
    assert(!undo_peek(&u, 1));
}
static void a_push_forgets_the_redo_and_empty_gives_nothing(void) {
    static step_t a, now;
    a = step(5, ST_SOUND, 0); now = step(6, 0, 0);
    fresh();
    assert(!undo_peek(&u, 0) && !undo_peek(&u, 1) && !undo_take(&u, 0, &now, &out) && !undo_take(&u, 1, &now, &out));
    undo_push(&u, &a);
    assert(undo_take(&u, 0, &now, &out) && undo_peek(&u, 1));
    undo_push(&u, &a);
    assert(!undo_peek(&u, 1));
}
static void turns_group(void) {
    fresh();
    assert(undo_turn_starts(&u, ST_KNOBS, 0));
    assert(!undo_turn_starts(&u, ST_KNOBS, 1000));
    assert(!undo_turn_starts(&u, ST_KNOBS, 3900));
    assert(undo_turn_starts(&u, ST_KNOBS, 7000));
    assert(undo_turn_starts(&u, ST_SOUND, 7100));                    // another kind of turning
    assert(!undo_turn_starts(&u, ST_SOUND, 7200));
    undo_turn_end(&u);
    assert(undo_turn_starts(&u, ST_SOUND, 7300));
    undo_turn_end(&u);
    assert(undo_turn_starts(&u, ST_KNOBS, 0xFFFFFF00u));
    assert(!undo_turn_starts(&u, ST_KNOBS, 100u));                  // the milliseconds came round
}
// asking whether a turn would begin a run does not begin it
static void asking_does_not_start_a_run(void) {
    fresh();
    assert(undo_turn_would_start(&u, ST_KNOBS, 100) && undo_turn_would_start(&u, ST_KNOBS, 100));
    assert(undo_turn_starts(&u, ST_KNOBS, 100));
    assert(!undo_turn_would_start(&u, ST_KNOBS, 200) && undo_turn_would_start(&u, ST_SOUND, 200));
    assert(undo_turn_would_start(&u, ST_KNOBS, 3100));
}
static void a_run_ends_with_a_push_or_a_take(void) {
    static step_t a;
    a = step(7, ST_LOAD, 0);
    fresh();
    assert(undo_turn_starts(&u, ST_KNOBS, 100));
    undo_push(&u, &a);
    undo_turn_starts(&u, ST_KNOBS, 200);
    assert(undo_take(&u, 0, &a, &out));
    assert(undo_turn_starts(&u, ST_KNOBS, 300));
}

int main(void) {
    two_steps_back_and_forward();
    knob_steps_are_dropped_before_big_ones();
    a_dropped_knob_step_still_forgets_the_redo();
    a_push_forgets_the_redo_and_empty_gives_nothing();
    turns_group();
    asking_does_not_start_a_run();
    a_run_ends_with_a_push_or_a_take();
    puts("undo: ok");
    return 0;
}
