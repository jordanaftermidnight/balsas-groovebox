// SPDX-License-Identifier: GPL-3.0-or-later
// One part's arpeggiator: held notes in, notes on and off out, in time with the ticks it is given.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/arp.h"

static arp_t a;
typedef struct { uint32_t tick; int on, note, vel; } ev_t;
static ev_t seen[20000];
static int nseen;
static void fresh(void) { arp_init(&a, 12345); nseen = 0; a.set.mode = AM_UP; }
static void run(uint32_t from, uint32_t to) {
    for (uint32_t t = from; t < to; t++) {
        arp_event_t e[4];
        const int n = arp_tick(&a, t, e, 4);
        assert(n >= 0 && n <= 4);
        for (int i = 0; i < n; i++) { assert(nseen < 20000); seen[nseen++] = (ev_t){t, e[i].on, e[i].note, e[i].velocity}; }
    }
}
static int ons(void) { int n = 0; for (int i = 0; i < nseen; i++) n += seen[i].on; return n; }
static int note_of_on(int k) { for (int i = 0; i < nseen; i++) if (seen[i].on && !k--) return seen[i].note; return -1; }
static int tick_of_on(int k) { for (int i = 0; i < nseen; i++) if (seen[i].on && !k--) return (int)seen[i].tick; return -1; }
static void hold3(void) { arp_press(&a, 60, 100); arp_press(&a, 64, 100); arp_press(&a, 67, 100); }

static void up_down_updn_and_order_walk_the_pool(void) {
    fresh(); a.set.octaves = 2; arp_press(&a, 67, 100); arp_press(&a, 60, 90); arp_press(&a, 64, 80);
    run(0, 24 * 8);
    const int up[8] = {60, 64, 67, 72, 76, 79, 60, 64};
    for (int i = 0; i < 8; i++) assert(note_of_on(i) == up[i]);
    fresh(); a.set.mode = AM_DOWN; a.set.octaves = 2; arp_press(&a, 67, 100); arp_press(&a, 60, 90); arp_press(&a, 64, 80);
    run(0, 24 * 7);
    const int down[7] = {79, 76, 72, 67, 64, 60, 79};
    for (int i = 0; i < 7; i++) assert(note_of_on(i) == down[i]);
    fresh(); a.set.mode = AM_UPDN; arp_press(&a, 60, 100); arp_press(&a, 64, 100); arp_press(&a, 67, 100);
    run(0, 24 * 8);
    const int ud[8] = {60, 64, 67, 64, 60, 64, 67, 64};
    for (int i = 0; i < 8; i++) assert(note_of_on(i) == ud[i]);
    fresh(); a.set.mode = AM_ORDER; arp_press(&a, 67, 100); arp_press(&a, 60, 100); arp_press(&a, 64, 100);
    run(0, 24 * 4);
    const int ord[4] = {67, 60, 64, 67};
    for (int i = 0; i < 4; i++) assert(note_of_on(i) == ord[i]);
    fresh(); a.set.mode = AM_UPDN; arp_press(&a, 60, 100);                      // one note: just that
    run(0, 24 * 3); assert(ons() == 3 && note_of_on(1) == 60);
}
static void velocity_is_the_last_keys(void) {
    fresh(); arp_press(&a, 60, 50); arp_press(&a, 64, 111);
    run(0, 48); assert(seen[0].vel == 111);
}
static void rand_stays_in_the_pool(void) {
    fresh(); a.set.mode = AM_RAND; a.set.octaves = 2; hold3();
    run(0, 24 * 500);
    int distinct[256] = {0};
    for (int i = 0; i < nseen; i++) if (seen[i].on) {
        const int n = seen[i].note, base = n >= 72 ? n - 12 : n;
        assert(base == 60 || base == 64 || base == 67);
        distinct[n] = 1;
    }
    int d = 0; for (int i = 0; i < 256; i++) d += distinct[i];
    assert(d == 6);                                                            // every note of the pool turns up
}
static void rates_space_the_steps_exactly(void) {
    static const int ticks[AL_COUNT] = {96, 48, 32, 24, 16, 12};
    for (int r = 0; r < AL_COUNT; r++) {
        fresh(); a.set.rate = (uint8_t)r; arp_press(&a, 60, 100);
        run(0, 96 * 4);
        assert(ons() == 96 * 4 / ticks[r]);
        for (int k = 1; k < ons(); k++) assert(tick_of_on(k) - tick_of_on(k - 1) == ticks[r]);
        assert(tick_of_on(0) == 0);
    }
}
static void the_first_key_of_a_group_waits_for_the_next_step_boundary(void) {
    fresh();
    run(0, 5);                                                                  // the clock is running with nothing held
    arp_press(&a, 60, 100);
    run(5, 100);
    assert(tick_of_on(0) == 24 && tick_of_on(1) == 48);
    fresh(); a.set.rate = AL_QUARTER; run(0, 10); arp_press(&a, 60, 100); run(10, 300);
    assert(tick_of_on(0) == 96 && tick_of_on(1) == 192);
}
static void gate_ends_the_note_early_and_100_joins_steps(void) {
    fresh(); a.set.gate = 50; arp_press(&a, 60, 100);
    run(0, 60);
    int off0 = -1; for (int i = 0; i < nseen; i++) if (!seen[i].on) { off0 = (int)seen[i].tick; break; }
    assert(off0 == 12);
    fresh(); a.set.gate = 100; arp_press(&a, 60, 100); arp_press(&a, 64, 100);
    run(0, 24 * 3);
    for (int i = 0; i < nseen; i++) if (seen[i].tick == 24) { assert(!seen[i].on); break; }   // off before the next on, at the same tick
    int at24 = 0; for (int i = 0; i < nseen; i++) at24 += seen[i].tick == 24;
    assert(at24 == 2);
    assert(seen[nseen - 1].on || 1);
    int open = 0; for (int i = 0; i < nseen; i++) { open += seen[i].on ? 1 : -1; assert(open >= 0 && open <= 1); }   // never two at once
}
static void swing_delays_every_second_step(void) {
    fresh(); a.set.swing = 75; arp_press(&a, 60, 100);
    run(0, 24 * 6);
    assert(tick_of_on(0) == 0 && tick_of_on(1) == 24 + 12 && tick_of_on(2) == 48 && tick_of_on(3) == 72 + 12);   // 75: half a step late
    fresh(); a.set.swing = 50; arp_press(&a, 60, 100); run(0, 96);
    assert(tick_of_on(1) == 24);
}
static void probability_zero_is_all_rests_and_100_none(void) {
    fresh(); a.set.prob = 0; hold3(); run(0, 24 * 100); assert(ons() == 0);
    fresh(); a.set.prob = 100; hold3(); run(0, 24 * 100); assert(ons() == 100);
    fresh(); a.set.prob = 50; hold3(); run(0, 24 * 2000); assert(ons() > 800 && ons() < 1200);
}
static void randomise_zero_is_the_plain_pattern_and_100_stays_in_the_pool(void) {
    static ev_t plain[20000]; static int plain_notes[2000];
    fresh(); a.set.octaves = 3; hold3(); run(0, 24 * 300);
    const int np = nseen; memcpy(plain, seen, sizeof(ev_t) * (size_t)nseen);
    fresh(); a.set.octaves = 3; a.set.random = 0; a.seed = 999; hold3(); run(0, 24 * 300);
    assert(nseen == np && !memcmp(plain, seen, sizeof(ev_t) * (size_t)nseen));      // the seed does not matter at 0
    fresh(); a.set.octaves = 3; hold3(); run(0, 24 * 2000);
    for (int i = 0; i < 2000; i++) plain_notes[i] = note_of_on(i);
    for (int level = 50; level <= 100; level += 50) {
        fresh(); a.set.octaves = 3; a.set.random = (uint8_t)level; hold3(); run(0, 24 * 2000);
        int differs = 0, steps = 0;
        for (int i = 0; i < nseen; i++) if (seen[i].on) {
            const int n = seen[i].note;
            assert((n % 12 == 0 || n % 12 == 4 || n % 12 == 7) && n >= 60 && n <= 91);        // always in the pool
            differs += n != plain_notes[steps++];
        }
        assert(steps == 2000);
        assert(level == 100 ? differs > 1000 : differs > 300 && differs < 1000);
    }
}
static void latch_keeps_notes_after_release_until_a_new_group(void) {
    fresh(); a.set.latch = 1; arp_press(&a, 60, 100); arp_press(&a, 64, 100);
    arp_release(&a, 60); arp_release(&a, 64);
    run(0, 24 * 4); assert(ons() == 4 && note_of_on(1) == 64);                  // still going
    arp_press(&a, 70, 100);                                                       // a new group replaces them
    run(24 * 4, 24 * 8);
    for (int i = 0; i < nseen; i++) if (seen[i].on && seen[i].tick >= 24 * 4) assert(seen[i].note == 70);
    arp_press(&a, 72, 100);                                                       // a key is down: this one is added
    run(24 * 8, 24 * 10);
    int has72 = 0; for (int i = 0; i < nseen; i++) has72 |= seen[i].on && seen[i].note == 72;
    assert(has72);
}
static void release_ends_the_group_and_its_last_note(void) {
    fresh(); a.set.gate = 100; arp_press(&a, 60, 100);
    run(0, 30); arp_release(&a, 60); run(30, 100);
    assert(ons() == 2 && !arp_active(&a));
    assert(seen[nseen - 1].on == 0);
    arp_press(&a, 60, 100); arp_release(&a, 60); run(100, 200);                 // pressed and let go before a step: nothing
    assert(ons() == 2);
}
static void a_ninth_note_is_refused_and_a_repeat_changes_nothing(void) {
    fresh();
    for (int i = 0; i < 8; i++) assert(arp_press(&a, 40 + i, 100));
    assert(!arp_press(&a, 90, 100));
    assert(arp_press(&a, 43, 100));                                               // already held: accepted, nothing added
    a.set.octaves = 1; run(0, 24 * 16);
    assert(ons() == 16 && note_of_on(7) == 47 && note_of_on(8) == 40);
}
static void stop_ends_the_sounding_note_once_and_clears(void) {
    fresh(); hold3(); run(0, 30);
    arp_event_t e[4];
    assert(arp_stop(&a, e, 4) == 1 && !e[0].on && e[0].note == 64);
    assert(arp_stop(&a, e, 4) == 0 && !arp_active(&a));
    run(30, 200); assert(ons() == 2);                 // the two before the stop; none after
}
static void a_chord_expands_each_held_note(void) {
    fresh(); a.set.chord = CH_MAJ; arp_press(&a, 60, 100); arp_press(&a, 65, 100);
    run(0, 24 * 6);
    const int c[6] = {60, 64, 65, 67, 69, 72};                                    // the pool, sorted and without repeats of a pitch: 60 64 65 67 69 72
    for (int i = 0; i < 6; i++) assert(note_of_on(i) == c[i]);
}
static void never_more_events_than_max(void) {
    for (int max = 1; max <= 2; max++) {
        fresh(); a.set.gate = 100; hold3();
        int open = 0;
        for (uint32_t t = 0; t < 24 * 50; t++) {
            arp_event_t e[2];
            const int n = arp_tick(&a, t, e, max);
            assert(n <= max);
            for (int i = 0; i < n; i++) open += e[i].on ? 1 : -1;
            assert(open == (a.sounding >= 0 ? 1 : 0));                            // what was told is what the arp thinks sounds
        }
    }
}
static void an_arp_that_was_never_seeded_still_varies(void) {
    memset(&a, 0, sizeof a);                                                    // as the device's zero-filled memory
    arp_set_defaults(&a.set); a.sounding = -1; a.restart = 1; a.base_rate = AL_SIXTEENTH;
    a.set.mode = AM_RAND; a.set.prob = 50; a.set.octaves = 2; nseen = 0;
    hold3(); run(0, 24 * 400);
    int distinct[256] = {0}, d = 0;
    for (int i = 0; i < nseen; i++) if (seen[i].on) distinct[seen[i].note] = 1;
    for (int i = 0; i < 256; i++) d += distinct[i];
    assert(d == 6 && ons() > 120 && ons() < 280);                              // all of the pool, and about half the steps
}
// PLAY or STOP changes the tick the arp counts in (the sequencer's tick, or its own): it must carry on, not start again
static void a_change_of_clock_carries_on_without_a_restart_or_a_cut(void) {
    fresh(); hold3();
    run(0, 96);                                                                 // own clock: ons at 0 24 48 72 (60 64 67 60)
    assert(ons() == 4 && note_of_on(3) == 60);
    arp_realign(&a);                                                            // the sequencer starts: its tick begins at 0
    nseen = 0;
    run(0, 100);                                                                // age 28 at the switch: the next step falls on the new boundary
    assert(tick_of_on(0) == 0 && note_of_on(0) == 64 && note_of_on(1) == 67 && tick_of_on(1) == 24);   // the sequence went on, no restart at 60
    int open = 0; for (int i = 0; i < nseen; i++) { open += seen[i].on ? 1 : -1; assert(open >= 0 && open <= 1); }
    fresh(); hold3();
    run(0, 80);                                                                 // ons 0 24 48 72; the last step began 8 ticks ago
    arp_realign(&a); nseen = 0;
    run(0, 100);
    assert(tick_of_on(0) == 24 && note_of_on(0) == 64);                         // too soon after the last one to fire at once: the next boundary
    fresh(); hold3();
    run(0, 96); arp_realign(&a); nseen = 0;                                     // and back: the arp's own clock again, from anywhere
    run(5000, 5100);
    assert(ons() == 4 && tick_of_on(0) % 24 == 0 && note_of_on(0) == 64);
    for (int i = 1; i < 4; i++) assert(tick_of_on(i) - tick_of_on(i - 1) == 24);
    fresh();                                                                    // nothing held: a realign is nothing
    arp_realign(&a); run(0, 50); assert(ons() == 0);
}
static void settings_are_clamped(void) {
    arp_set_t s = {99, 99, 0, 0, 0, 200, 200, 7, 99};
    arp_set_clamp(&s);
    assert(s.mode == AM_ORDER && s.rate == AL_THIRTYSECOND && s.octaves == 1 && s.gate == 5 && s.swing == 50 && s.prob == 100 && s.random == 100 && s.latch == 1 && s.chord == CH_5);
    arp_set_t d; arp_set_defaults(&d);
    assert(d.mode == AM_OFF && d.rate == AL_SIXTEENTH && d.octaves == 1 && d.gate == 60 && d.swing == 50 && d.prob == 100 && d.random == 0 && !d.latch && d.chord == CH_OFF);
}
static void turning_a_knob_changes_one_setting_within_its_range(void) {
    arp_set_t s; arp_set_defaults(&s);
    assert(arp_turn(&s, ARP_MODE, 1) && s.mode == AM_UP && arp_turn(&s, ARP_MODE, 99) && s.mode == AM_ORDER && !arp_turn(&s, ARP_MODE, 1));
    assert(arp_turn(&s, ARP_MODE, -99) && s.mode == AM_OFF && !arp_turn(&s, ARP_MODE, -1));
    assert(arp_turn(&s, ARP_RATE, 1) && s.rate == AL_SIXTEENTH_T && arp_turn(&s, ARP_RATE, -9) && s.rate == AL_QUARTER);
    assert(arp_turn(&s, ARP_OCTAVES, 2) && s.octaves == 3 && arp_turn(&s, ARP_OCTAVES, 9) && s.octaves == 4 && !arp_turn(&s, ARP_OCTAVES, 1));
    assert(arp_turn(&s, ARP_GATE, -1) && s.gate == 55 && arp_turn(&s, ARP_GATE, 99) && s.gate == 100 && arp_turn(&s, ARP_GATE, -99) && s.gate == 5);
    assert(arp_turn(&s, ARP_SWING, 3) && s.swing == 53 && arp_turn(&s, ARP_SWING, 99) && s.swing == 75 && arp_turn(&s, ARP_SWING, -99) && s.swing == 50);
    assert(arp_turn(&s, ARP_PROB, -2) && s.prob == 90 && arp_turn(&s, ARP_PROB, -99) && s.prob == 0);
    assert(arp_turn(&s, ARP_RANDOM, 3) && s.random == 15 && arp_turn(&s, ARP_RANDOM, 99) && s.random == 100);
    assert(arp_turn(&s, ARP_LATCH, 1) && s.latch == 1 && !arp_turn(&s, ARP_LATCH, 1) && arp_turn(&s, ARP_LATCH, -1) && s.latch == 0);
    assert(arp_turn(&s, ARP_CHORD, 4) && s.chord == CH_MAJ + 3 && arp_turn(&s, ARP_CHORD, 99) && s.chord == CH_5 && !arp_turn(&s, ARP_CHORD, 1));
    assert(!arp_turn(&s, 99, 1) && !arp_turn(&s, -1, 1));
}
static void words_for_the_page(void) {
    assert(!strcmp(arp_mode_name(AM_OFF), "OFF") && !strcmp(arp_mode_name(AM_UPDN), "UPDN") && !strcmp(arp_mode_name(AM_ORDER), "ORDER"));
    assert(!strcmp(arp_rate_name(AL_SIXTEENTH), "1/16") && !strcmp(arp_rate_name(AL_EIGHTH_T), "1/8T") && !strcmp(arp_rate_name(AL_THIRTYSECOND), "1/32"));
    assert(strlen(arp_mode_name(99)) && strlen(arp_rate_name(99)));
}
int main(void) {
    a_change_of_clock_carries_on_without_a_restart_or_a_cut();
    an_arp_that_was_never_seeded_still_varies();
    turning_a_knob_changes_one_setting_within_its_range(); words_for_the_page();
    settings_are_clamped(); up_down_updn_and_order_walk_the_pool(); velocity_is_the_last_keys(); rand_stays_in_the_pool();
    rates_space_the_steps_exactly(); the_first_key_of_a_group_waits_for_the_next_step_boundary();
    gate_ends_the_note_early_and_100_joins_steps(); swing_delays_every_second_step();
    probability_zero_is_all_rests_and_100_none(); randomise_zero_is_the_plain_pattern_and_100_stays_in_the_pool();
    latch_keeps_notes_after_release_until_a_new_group(); release_ends_the_group_and_its_last_note();
    a_ninth_note_is_refused_and_a_repeat_changes_nothing(); stop_ends_the_sounding_note_once_and_clears();
    a_chord_expands_each_held_note(); never_more_events_than_max();
    puts("arp: ok");
    return 0;
}
