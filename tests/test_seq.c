// SPDX-License-Identifier: GPL-3.0-or-later
// The sequencer's timing: a pattern and ticks in, notes, hits and locks out.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/seq.h"

static sq_pattern_t pat;
static sq_player_t pl;
typedef struct { int tick, kind, track, a, b; } seen_t;
static seen_t seen[40000];
static int nseen;

static void fresh(void) { sq_clear(&pat); sq_start(&pl, 1); nseen = 0; }
static void run(int from, int ticks) {
    sq_event_t ev[SQ_MAX_EVENTS];
    for (int t = from; t < from + ticks; t++) {
        const int n = sq_tick(&pl, &pat, ev, SQ_MAX_EVENTS);
        assert(n >= 0 && n < SQ_MAX_EVENTS);
        for (int i = 0; i < n; i++) {
            assert(nseen < 40000);
            seen[nseen++] = (seen_t){t, ev[i].kind, ev[i].track, ev[i].a, ev[i].b};
        }
    }
}
static int count(int kind) { int n = 0; for (int i = 0; i < nseen; i++) n += seen[i].kind == kind; return n; }
// the tick of the n-th event of that kind (and track, -1 any), -1 none
static int when(int kind, int track, int n) {
    for (int i = 0; i < nseen; i++)
        if (seen[i].kind == kind && (track < 0 || seen[i].track == track) && !n--) return seen[i].tick;
    return -1;
}
static sq_step_t *note(int track, int step, int midi) {
    sq_step_t *s = &pat.synth[track][step];
    s->note[0] = (uint8_t)midi; s->count = 1;
    return s;
}

static void an_empty_pattern_is_silent(void) {
    fresh(); run(0, 2000);
    assert(!nseen);
}
static void a_note_starts_on_its_step_and_ends_after_its_length(void) {
    fresh(); note(0, 4, 60)->length = 10; note(0, 4, 60)->velocity = 90;
    run(0, 384);
    assert(count(SQ_ON) == 1 && when(SQ_ON, 0, 0) == 96 && when(SQ_OFF, 0, 0) == 106);
    assert(seen[0].a == 60 && seen[0].b == 90);
}
static void lanes_loop_at_their_own_length(void) {
    fresh(); pat.length[0] = 4; pat.length[1] = 6; note(0, 0, 40); note(1, 0, 50);
    run(0, 4 * 6 * 24);
    assert(when(SQ_ON, 0, 1) == 96 && when(SQ_ON, 1, 1) == 144);
    int a = 0, b = 0;
    for (int i = 0; i < nseen; i++) if (seen[i].kind == SQ_ON) { a += seen[i].track == 0; b += seen[i].track == 1; }
    assert(a == 6 && b == 4);
}
static void swing_delays_every_second_step(void) {
    fresh(); pat.swing = 75; note(0, 0, 40); note(0, 1, 41); note(0, 2, 42); note(0, 3, 43);
    run(0, 96);
    assert(when(SQ_ON, 0, 0) == 0 && when(SQ_ON, 0, 1) == 36 && when(SQ_ON, 0, 2) == 48 && when(SQ_ON, 0, 3) == 84);
    fresh(); pat.swing = 50; note(0, 1, 41); run(0, 96);
    assert(when(SQ_ON, 0, 0) == 24);
}
static void nudge_moves_a_step_early_or_late(void) {
    fresh(); note(0, 2, 40)->nudge = -5; note(1, 2, 40)->nudge = 7; run(0, 384);
    assert(when(SQ_ON, 0, 0) == 43 && when(SQ_ON, 1, 0) == 55);
    fresh(); pat.length[0] = 4; note(0, 0, 40)->nudge = -6; run(0, 200);
    assert(when(SQ_ON, 0, 0) == 0);                                  // at the start it cannot be early
    assert(when(SQ_ON, 0, 1) == 90 && when(SQ_ON, 0, 2) == 186);
}
static void ratchets_split_the_step(void) {
    fresh(); sq_step_t *s = note(0, 0, 40); s->ratchet = 3; s->length = 100; run(0, 24);
    assert(count(SQ_ON) == 3 && when(SQ_ON, 0, 1) == 8 && when(SQ_ON, 0, 2) == 16);
    assert(count(SQ_OFF) == 3 && when(SQ_OFF, 0, 0) == 7);           // each ends before the next
}
static void chance_decides_once_a_pass_for_all_its_ratchets(void) {
    fresh(); pat.length[0] = 1; sq_step_t *s = note(0, 0, 40); s->chance = 0; run(0, 2400);
    assert(!nseen);
    fresh(); pat.length[0] = 1; s = note(0, 0, 40); s->chance = 50; s->ratchet = 4;
    run(0, 24 * 1000);
    const int ons = count(SQ_ON);
    assert(ons % 4 == 0 && ons > 1600 && ons < 2400);
}
static void locks_hold_until_the_lane_plays_again(void) {
    fresh(); pat.length[0] = 4;
    sq_step_t *s = note(0, 0, 40);
    s->lock[0].id = 2; s->lock[0].value = 99;
    note(0, 2, 41);
    run(0, 96);
    assert(count(SQ_LOCK) == 1 && count(SQ_UNLOCK) == 1);
    assert(seen[0].kind == SQ_LOCK && seen[0].a == 2 && seen[0].b == 99 && seen[1].kind == SQ_ON);   // locked first
    assert(when(SQ_UNLOCK, 0, 0) == 48);
    for (int i = 0; i < nseen; i++) if (seen[i].kind == SQ_UNLOCK) assert(seen[i].a == 2);
}
static void stopping_releases_notes_and_locks(void) {
    sq_event_t ev[SQ_MAX_EVENTS];
    fresh(); sq_step_t *s = note(0, 0, 40); s->length = 200; s->lock[0].id = 3; s->lock[0].value = 1;
    pat.synth[2][0].count = 3; pat.synth[2][0].note[0] = 60; pat.synth[2][0].note[1] = 64; pat.synth[2][0].note[2] = 67;
    pat.synth[2][0].length = 200;
    run(0, 5);
    assert(count(SQ_ON) == 4);
    const int n = sq_stop(&pl, ev, SQ_MAX_EVENTS);
    int offs = 0, unlocks = 0;
    for (int i = 0; i < n; i++) { offs += ev[i].kind == SQ_OFF; unlocks += ev[i].kind == SQ_UNLOCK; }
    assert(offs == 4 && unlocks == 1 && sq_stop(&pl, ev, SQ_MAX_EVENTS) == 0);
    assert(sq_tick(&pl, &pat, ev, SQ_MAX_EVENTS) == 0);              // stopped: nothing more
}
static void a_new_step_ends_the_note_before_it(void) {
    fresh(); note(0, 0, 40)->length = 200; note(0, 1, 40)->length = 4; run(0, 48);
    assert(count(SQ_ON) == 2 && when(SQ_OFF, 0, 0) == 24 && when(SQ_OFF, 0, 1) == 28);
}
static void drum_lanes_hit_and_lock_on_their_own(void) {
    fresh(); pat.length[SQ_DRUMS] = 4;
    pat.drum[0][0].velocity = 100; pat.drum[0][0].lock[0].id = 1; pat.drum[0][0].lock[0].value = 80;
    pat.drum[0][3].velocity = 60; pat.drum[2][3].velocity = 61; pat.drum[1][0].velocity = 0;
    run(0, 96);
    assert(count(SQ_HIT) == 3 && count(SQ_LOCK) == 1 && count(SQ_UNLOCK) == 0);   // lane 0 has not played again
    for (int i = 0; i < nseen; i++) if (seen[i].kind == SQ_LOCK) assert(seen[i].track == SQ_DRUMS + 0 && seen[i].a == 1);
    run(96, 24);
    assert(count(SQ_UNLOCK) == 0 && count(SQ_LOCK) == 2);            // the same step again: locked anew, not unlocked
}
static void a_full_pattern_never_overflows_a_tick(void) {
    fresh();
    for (int t = 0; t < SQ_SYNTHS; t++)
        for (int i = 0; i < SQ_STEPS; i++) {
            sq_step_t *s = &pat.synth[t][i];
            s->count = SQ_NOTES; s->ratchet = 4; s->length = 255;
            for (int n = 0; n < SQ_NOTES; n++) s->note[n] = (uint8_t)(40 + n);
            for (int l = 0; l < SQ_LOCKS; l++) { s->lock[l].id = (uint8_t)l; s->lock[l].value = (uint8_t)i; }
        }
    for (int i = 0; i < SQ_STEPS; i++)
        for (int l = 0; l < SQ_LANES; l++) {
            pat.drum[i][l].velocity = 100; pat.drum[i][l].ratchet = 4;
            pat.drum[i][l].lock[0].id = 0; pat.drum[i][l].lock[1].id = 1;
        }
    for (int t = 0; t < SQ_TRACKS; t++) pat.length[t] = SQ_STEPS;
    run(0, 24 * 70);
    assert(count(SQ_ON) > 1000 && count(SQ_HIT) > 1000);
}
static void junk_in_a_pattern_does_no_harm(void) {
    sq_event_t ev[SQ_MAX_EVENTS];
    memset(&pat, 0xFF, sizeof pat);
    sq_start(&pl, 0);
    for (int t = 0; t < 5000; t++) assert(sq_tick(&pl, &pat, ev, SQ_MAX_EVENTS) <= SQ_MAX_EVENTS);
    memset(&pat, 0, sizeof pat);                                     // lengths 0
    sq_start(&pl, 7);
    for (int t = 0; t < 100; t++) assert(sq_tick(&pl, &pat, ev, SQ_MAX_EVENTS) == 0);
}

static int ticks_over(sq_clock_t *c, float bpm, int seconds, int *most) {
    int n = 0;
    *most = 0;
    for (int i = 0; i < seconds * 44100 / 32; i++) {
        const int k = sq_clock_ticks(c, bpm, 32);
        assert(k >= 0);
        n += k;
        *most = k > *most ? k : *most;
    }
    return n;
}
static void clock_gives_the_right_number_of_ticks(void) {
    const float bpm[3] = {120.f, 87.3f, 240.f};
    for (int b = 0; b < 3; b++) {
        sq_clock_t c; int most;
        sq_clock_reset(&c);
        const int n = ticks_over(&c, bpm[b], 60, &most);
        const float want = bpm[b] * 96.f;                              // ticks in 60 s
        assert(n >= (int)want - 1 && n <= (int)want + 2);
        assert(most <= 1);                                             // never two in one slice
    }
}
static void clock_follows_a_tempo_change(void) {
    sq_clock_t c; int most;
    sq_clock_reset(&c);
    const int n = ticks_over(&c, 100.f, 60, &most) + ticks_over(&c, 140.f, 60, &most);
    assert(n >= 9600 + 13440 - 2 && n <= 9600 + 13440 + 3);
}
static void clock_never_gives_two_ticks_up_to_300_bpm(void) {
    sq_clock_t c; int most;
    sq_clock_reset(&c);
    ticks_over(&c, 300.f, 20, &most);
    assert(most == 1);
}
static void clock_reset_starts_a_fresh_tick(void) {
    sq_clock_t c;
    sq_clock_reset(&c);
    assert(sq_clock_ticks(&c, 120.f, 32) == 1);
    for (int i = 0; i < 100; i++) sq_clock_ticks(&c, 120.f, 32);
    sq_clock_reset(&c);
    assert(sq_clock_ticks(&c, 120.f, 32) == 1);
}
static void clock_bad_tempo_is_clamped(void) {
    const float bad[5] = {0.f, -5.f, 1e9f, 1e-9f, 0.f / 0.f};
    for (int b = 0; b < 5; b++) {
        sq_clock_t c; int most;
        sq_clock_reset(&c);
        const int n = ticks_over(&c, bad[b], 5, &most);
        assert(n >= 0 && n <= 5 * 300 * 96 / 60 + 3 && most <= 1);
    }
}

// following MIDI clock: ticks stay within 3 of four a clock, whatever the tempo estimate says
static void following_a_clock_holds_the_ticks_to_the_clocks(void) {
    const float guess[3] = {0.995f, 1.005f, 1.0f};
    for (int g = 0; g < 3; g++) {
        sq_clock_t c; sq_follow_t f;
        double clock_at = 0.0, now = 0.0;
        uint32_t clocks = 0;
        const double per_clock = 44100.0 * 60.0 / (120.0 * 24.0);                 // samples
        sq_clock_reset(&c);
        sq_follow_reset(&f, 0);
        int worst = 0;
        for (long slice = 0; slice < 44100L * 300 / 32; slice++) {
            while (clock_at <= now) { clocks++; clock_at += per_clock; }
            const int free_run = sq_clock_ticks(&c, 120.f * guess[g], 32);
            const int n = sq_follow(&f, clocks, free_run);
            assert(n >= 0 && n <= 8);
            const int off = (int)f.done - (int)(4u * clocks);
            worst = off > worst ? off : -off > worst ? -off : worst;
            now += 32;
        }
        assert(worst <= 4);
    }
}
static void following_catches_up_after_a_stall_and_waits_for_a_late_clock(void) {
    sq_follow_t f;
    sq_follow_reset(&f, 100);
    assert(sq_follow(&f, 100, 1) == 1);
    assert(sq_follow(&f, 100, 1) == 1 && sq_follow(&f, 100, 1) == 1);                                 /* up to three ahead */
    assert(sq_follow(&f, 100, 1) == 0 && sq_follow(&f, 100, 1) == 0);                                 /* then it waits */
    assert(sq_follow(&f, 110, 0) == 16 && sq_follow(&f, 110, 0) == 16 && sq_follow(&f, 110, 0) == 5 && f.done == 40);   /* 10 clocks at once: made up, 16 a slice at most */
    assert(sq_follow(&f, 110, 0) == 0);
    sq_follow_reset(&f, 5000);
    assert(sq_follow(&f, 5000, 0) == 0);
}

static void swung_and_nudged_steps_landing_together_never_overflow_a_tick(void) {
    fresh();
    pat.swing = 75;
    for (int t = 0; t < SQ_SYNTHS; t++)
        for (int i = 0; i < 16; i++) {
            sq_step_t *s = &pat.synth[t][i];
            s->count = SQ_NOTES; s->nudge = (int8_t)(i & 1 ? 1 : -11); s->ratchet = 4;
            for (int l = 0; l < SQ_LOCKS; l++) { s->lock[l].id = (uint8_t)(l + (i & 1 ? 0 : 4)); s->lock[l].value = 1; }
        }
    for (int i = 0; i < 16; i++)
        for (int l = 0; l < SQ_LANES; l++) {
            sq_hit_t *h = &pat.drum[i][l];
            h->velocity = 100; h->nudge = (int8_t)(i & 1 ? 1 : -11); h->ratchet = 4;
            h->lock[0].id = (uint8_t)(i & 1 ? 0 : 2); h->lock[1].id = (uint8_t)(i & 1 ? 1 : 3);
        }
    run(0, 24 * 40);                               // run() asserts that no tick fills the event buffer
}
static void a_lane_can_let_go_of_its_locks(void) {
    sq_event_t ev[SQ_MAX_EVENTS];
    fresh();
    note(1, 0, 60)->lock[0] = (sq_lock_t){2, 77};
    run(0, 1);
    assert(count(SQ_LOCK) == 1);
    assert(sq_unlock_lane(&pl, 1, ev, SQ_MAX_EVENTS) == 1 && ev[0].kind == SQ_UNLOCK && ev[0].track == 1 && ev[0].a == 2);
    assert(sq_unlock_lane(&pl, 1, ev, SQ_MAX_EVENTS) == 0);                       // nothing left to let go
    note(1, 0, 60)->lock[0] = (sq_lock_t){3, 5};
    run(1, 24 * 16);                                                              // the lane plays on; its lock comes back
    assert(count(SQ_LOCK) == 2);
    assert(sq_unlock_lane(&pl, SQ_SYNTHS + 2, ev, SQ_MAX_EVENTS) == 0 && sq_unlock_lane(&pl, 99, ev, SQ_MAX_EVENTS) == 0);
    pat.drum[0][2].velocity = 90; pat.drum[0][2].lock[0] = (sq_lock_t){1, 9};
    run(24 * 16 + 1, 24 * 16);
    assert(sq_unlock_lane(&pl, SQ_SYNTHS + 2, ev, SQ_MAX_EVENTS) == 1 && ev[0].track == SQ_DRUMS + 2 && ev[0].a == 1);
}
static void random_zero_changes_nothing(void) {
    sq_pattern_t keep;
    fresh();
    for (int t = 0; t < SQ_SYNTHS; t++) for (int s = 0; s < 16; s += 2) { note(t, s, 40 + t + s)->chance = 80; }
    for (int s = 0; s < 16; s += 3) for (int l = 0; l < 3; l++) { pat.drum[s][l].velocity = 90; pat.drum[s][l].chance = 70; }
    keep = pat;
    run(0, 24 * 16 * 20);
    static seen_t plain[40000]; const int np = nseen; memcpy(plain, seen, sizeof(seen_t) * (size_t)np);
    pat = keep; pat.random = 1; sq_start(&pl, 1); nseen = 0;                     // 1 is below any effect: still the same
    run(0, 24 * 16 * 20);
    assert(nseen == np && !memcmp(plain, seen, sizeof(seen_t) * (size_t)np));
    pat = keep; pat.random = 0; sq_start(&pl, 1); nseen = 0;
    run(0, 24 * 16 * 20);
    assert(nseen == np && !memcmp(plain, seen, sizeof(seen_t) * (size_t)np));
}
static void dropouts_follow_the_chance(void) {
    fresh(); pat.random = 100; pat.length[0] = 64;
    for (int s = 0; s < 64; s++) note(0, s, 60 + s % 5);
    int with = 0;
    run(0, 24 * 64 * 30);
    with = count(SQ_ON);
    assert(with > 64 * 30 * 40 / 100 && with < 64 * 30 * 60 / 100);               // 50 % of 1920 steps dropped, give or take
    fresh(); pat.random = 40; pat.length[0] = 64;
    for (int s = 0; s < 64; s++) note(0, s, 60);
    run(0, 24 * 64 * 30);
    assert(count(SQ_ON) > 64 * 30 * 74 / 100 && count(SQ_ON) < 64 * 30 * 86 / 100);   // 20 %
}
static void ghost_notes_come_only_from_the_lanes_own_notes_and_an_empty_lane_stays_silent(void) {
    fresh(); pat.random = 100; pat.length[0] = 16; pat.length[1] = 16;
    note(0, 0, 50); note(0, 4, 57); note(0, 8, 62);                               // the lane's own notes
    run(0, 24 * 16 * 200);
    int ghosts = 0;
    for (int i = 0; i < nseen; i++) if (seen[i].kind == SQ_ON && seen[i].track == 0) {
        assert(seen[i].a == 50 || seen[i].a == 57 || seen[i].a == 62);
        const int step = (seen[i].tick % (24 * 16)) / 24;
        ghosts += step != 0 && step != 4 && step != 8;
    }
    assert(ghosts > 0 && count(SQ_ON) > 0);
    for (int i = 0; i < nseen; i++) assert(seen[i].track != 1);                   // lane 1 has no notes: silent
    sq_pattern_t keep = pat;
    pat.random = 100;
    run(24 * 16 * 200, 24 * 16 * 50);
    assert(!memcmp(&keep, &pat, sizeof pat));                                     // playing never changes the pattern
}
static void ghost_notes_are_picked_from_all_of_the_lanes_notes(void) {
    fresh(); pat.random = 100; pat.length[0] = 64;
    for (int s = 0; s < 40; s++) note(0, s, 30 + s);                              // 40 notes, steps 0 to 39; steps 40 to 63 are empty
    run(0, 24 * 64 * 150);
    int high = 0;
    for (int i = 0; i < nseen; i++) if (seen[i].kind == SQ_ON && (seen[i].tick % (24 * 64)) / 24 >= 40) high += seen[i].a >= 30 + 25;
    assert(high > 50);                                                            // ghosts reach the notes past the 25th
}
static void drum_ghosts_and_dropouts(void) {
    fresh(); pat.random = 100; pat.length[SQ_DRUMS] = 16;
    pat.drum[0][2].velocity = 100; pat.drum[8][2].velocity = 100;
    run(0, 24 * 16 * 300);
    int ghosts = 0, real = 0;
    for (int i = 0; i < nseen; i++) if (seen[i].kind == SQ_HIT) {
        assert(seen[i].track == 2);                                               // only the lane that has hits
        const int step = (seen[i].tick % (24 * 16)) / 24;
        if (step == 0 || step == 8) real++; else { ghosts++; assert(seen[i].a == 70); }
    }
    assert(ghosts > 0 && real > 0 && real < 2 * 300);
}
static void a_switch_ends_notes_and_locks_and_restarts_the_lanes_but_keeps_playing(void) {
    sq_event_t ev[SQ_MAX_EVENTS];
    fresh();
    sq_step_t *x = note(2, 0, 60);
    x->length = 200;                                   /* a long note, still sounding at the switch */
    x->lock[0].id = 3; x->lock[0].value = 77;
    pat.length[2] = 4;
    run(0, 30);                                        /* the note is on, its lock in force */
    assert(count(SQ_ON) == 1 && count(SQ_OFF) == 0);
    const uint32_t tick = pl.tick;
    int n = sq_switch(&pl, ev, SQ_MAX_EVENTS);
    int offs = 0, unlocks = 0;
    for (int i = 0; i < n; i++) { offs += ev[i].kind == SQ_OFF && ev[i].a == 60; unlocks += ev[i].kind == SQ_UNLOCK && ev[i].a == 3; }
    assert(offs == 1 && unlocks == 1);
    assert(pl.playing && pl.tick == tick);             /* the clock goes on */
    for (int t = 0; t < SQ_TRACKS; t++) assert(pl.pos[t] == 0);
    nseen = 0;
    run(0, 1);
    assert(count(SQ_ON) == 1);                         /* step 1 sounds on the very next tick */
    sq_stop(&pl, ev, SQ_MAX_EVENTS);
    assert(sq_switch(&pl, ev, SQ_MAX_EVENTS) == 0 && !pl.playing);   /* a stopped player is not started by it */
}
int main(void) {
    ghost_notes_are_picked_from_all_of_the_lanes_notes();
    a_switch_ends_notes_and_locks_and_restarts_the_lanes_but_keeps_playing();
    random_zero_changes_nothing(); dropouts_follow_the_chance();
    ghost_notes_come_only_from_the_lanes_own_notes_and_an_empty_lane_stays_silent(); drum_ghosts_and_dropouts();
    swung_and_nudged_steps_landing_together_never_overflow_a_tick();
    a_lane_can_let_go_of_its_locks();
    following_a_clock_holds_the_ticks_to_the_clocks();
    following_catches_up_after_a_stall_and_waits_for_a_late_clock();
    an_empty_pattern_is_silent();
    a_note_starts_on_its_step_and_ends_after_its_length();
    lanes_loop_at_their_own_length();
    swing_delays_every_second_step();
    nudge_moves_a_step_early_or_late();
    ratchets_split_the_step();
    chance_decides_once_a_pass_for_all_its_ratchets();
    locks_hold_until_the_lane_plays_again();
    stopping_releases_notes_and_locks();
    a_new_step_ends_the_note_before_it();
    drum_lanes_hit_and_lock_on_their_own();
    a_full_pattern_never_overflows_a_tick();
    junk_in_a_pattern_does_no_harm();
    clock_gives_the_right_number_of_ticks();
    clock_follows_a_tempo_change();
    clock_never_gives_two_ticks_up_to_300_bpm();
    clock_reset_starts_a_fresh_tick();
    clock_bad_tempo_is_clamped();
    puts("seq: ok");
    return 0;
}
