// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "../firmware/safety.h"
#include "../firmware/audio_logic.h"

static void test_garbage_ram_never_enters_update(void) {
    guard_t g = {0xDEADBEEF, 0xFFFFFFFF, 7, 0xAAAA, 5};
    assert(guard_boot(&g) == 0 && g.pending == 1 && g.failed == 0 && g.crash_left == 0);
    guard_t h = {GUARD_MAGIC, 9, 9, 9, 9};           /* right magic, impossible values */
    assert(guard_boot(&h) == 0 && h.failed == 0 && h.crash_left == 0);
}
static void test_third_boot_after_two_failures_enters_update(void) {
    guard_t g = {0};
    assert(guard_boot(&g) == 0);
    assert(guard_boot(&g) == 0);
    assert(guard_boot(&g) == 1 && g.pending == 0 && g.failed == 0);
}
static void test_healthy_boot_clears_count(void) {
    guard_t g = {0};
    guard_boot(&g); guard_boot(&g); guard_ok(&g);
    assert(guard_boot(&g) == 0 && guard_boot(&g) == 0);
}
static void test_armed_crash_lasts_exactly_two_boots(void) {
    guard_t g = {0};
    guard_boot(&g); guard_ok(&g); guard_arm_crash(&g, 0);
    assert(guard_boot(&g) == 0 && guard_take_crash(&g) == CRASH_AT_BOOT);
    assert(guard_boot(&g) == 0 && guard_take_crash(&g) == CRASH_AT_BOOT);
    assert(guard_boot(&g) == 1);
    assert(guard_boot(&g) == 0 && guard_take_crash(&g) == 0);
}
static void test_late_crash_is_reported_as_in_loop(void) {
    guard_t g = {0};
    guard_boot(&g); guard_ok(&g); guard_arm_crash(&g, 1);
    assert(guard_boot(&g) == 0 && guard_take_crash(&g) == CRASH_IN_LOOP);
    assert(guard_boot(&g) == 0 && guard_take_crash(&g) == CRASH_IN_LOOP);
    assert(guard_boot(&g) == 1);
}
/* the tick counter is not reset by a reboot: the first interrupt must not count what ran before */
static void test_clock_starts_at_zero_whatever_the_counter_holds(void) {
    msclock_t c;
    clock_start(&c, 3000000000u);
    assert(clock_step(&c, 3000000000u + 99u, 100u) == 0);
    assert(clock_step(&c, 3000000000u + 100u, 100u) == 1);
    assert(clock_step(&c, 3000000000u + 450u, 100u) == 3);
    assert(clock_step(&c, 3000000000u + 500u, 100u) == 1);   /* the 50 left over was kept */
    clock_start(&c, 0xFFFFFFF0u);                           /* across the 32-bit wrap */
    assert(clock_step(&c, 0x00000060u, 100u) == 1);
}
static void test_hold(void) {
    hold_t h = {0};
    assert(hold_step(&h, 1, 100) == 0);
    assert(hold_step(&h, 1, 2100) == 0);          /* 2000 ms: not yet shown */
    assert(hold_step(&h, 1, 2101) == 3);
    assert(hold_step(&h, 1, 4101) == 1);
    assert(hold_step(&h, 0, 4500) == 0);          /* released: cancelled */
    assert(hold_step(&h, 1, 4600) == 0);          /* counts again from here */
    assert(hold_step(&h, 1, 9600) == 1);
    assert(hold_step(&h, 1, 9601) == HOLD_GO);
}
static void test_flash_part(void) {
    assert(flash_part_ok(0x856014));
    assert(!flash_part_ok(0xB36014) && !flash_part_ok(0) && !flash_part_ok(0xFFFFFF));
}
static void one_long_block_does_not_shed(void) {
    shed_t s = {0};
    assert(!shed_step(&s, 1000) && !shed_step(&s, 2600) && !shed_step(&s, 1000) && !shed_step(&s, 2600));
}
static void two_long_blocks_shed(void) {
    shed_t s = {0};
    assert(!shed_step(&s, 2468));
    assert(shed_step(&s, 3000));
    assert(!shed_step(&s, 2467) && !shed_step(&s, 2467));   /* exactly the line is not over it */
}
static void dac_clamps(void) {
    assert(sample_to_dac(0.f, 1.f) == 0);
    assert(sample_to_dac(4.f, 1.f) == 8388607 && sample_to_dac(-4.f, 1.f) == -8388607);
    assert(sample_to_dac(0.5f, 1.f) == 4194303 && sample_to_dac(1.f, 0.f) == 0);
    float zero = 0.f, nan = zero / zero;
    assert(sample_to_dac(nan, 1.f) == 0);
}
/* the loudest the unit may ever be: half of full scale (-6 dB), whatever the engine puts out */
static void full_volume_and_full_signal_stay_6db_under_full_scale(void) {
    const int32_t ceiling = 1 << 22;                /* half of the converter's 24-bit full scale */
    for (int adc = 0; adc <= 5000; adc++) {
        assert(sample_to_dac(100.f, pot_gain(adc)) <= ceiling);
        assert(sample_to_dac(-100.f, pot_gain(adc)) >= -ceiling);
    }
    assert(sample_to_dac(1.f, pot_gain(1023)) == ceiling - 1);
}
static void pot_ends(void) {
    assert(pot_gain(0) == 0.f && pot_gain(7) == 0.f && pot_gain(1023) == MAX_GAIN);
    assert(pot_gain(-1) == 0.f && pot_gain(5000) == MAX_GAIN && MAX_GAIN == 0.5f);
    assert(pot_gain(512) > 0.1f && pot_gain(512) < 0.15f);
}
static void last_key_wins_and_nothing_sticks(void) {
    keys_t k = {0, -1};
    assert(keys_step(&k, 0) == KEYS_SAME);
    assert(keys_step(&k, 1u << 4) == 57);                    /* key 4 = MIDI 53 + 4 */
    assert(keys_step(&k, 1u << 4) == KEYS_SAME);
    assert(keys_step(&k, (1u << 4) | (1u << 9)) == 62);      /* the newer key */
    assert(keys_step(&k, 1u << 4) == 57);                    /* released: back to the one still held */
    assert(keys_step(&k, 0) == KEYS_OFF);
    assert(keys_step(&k, 0) == KEYS_SAME);
    assert(keys_step(&k, (1u << 2) | (1u << 26)) == 79);     /* both at once: the higher */
    assert(keys_step(&k, 1u << 26) == KEYS_SAME);            /* releasing the silent one changes nothing */
    assert(keys_step(&k, 1u << 3) == 56);                    /* swap in one step */
    assert(keys_step(&k, 0) == KEYS_OFF);
}
/* full travel in about 32 clicks, so a change is heard at once; never outside 0..127 */
static void knob_covers_its_range_in_about_32_clicks(void) {
    int v = 0, clicks = 0;
    while (v < 127) { v = knob_apply(v, 1); clicks++; }
    assert(clicks >= 30 && clicks <= 34);
    assert(knob_apply(127, 1) == 127 && knob_apply(0, -1) == 0 && knob_apply(60, 0) == 60);
    assert(knob_apply(2, -1) == 0 && knob_apply(10, 100) == 127 && knob_apply(40, 3) == 52);
}
/* encoder numbers as found on the unit: 0 SELECT, 1 ALGORITHM, 2..5 K1..K4, 6 PRESETS */
static void encoders_follow_the_panel(void) {
    assert(knob_route(2, 0) == P_CUTOFF && knob_route(3, 0) == P_RESONANCE);
    assert(knob_route(4, 0) == P_ATTACK && knob_route(5, 0) == P_RELEASE);
    assert(knob_route(1, 0) == P_TIMBRE && knob_route(1, 1) == P_COLOR);     /* FX held */
    assert(knob_route(0, 0) == P_FENV);
    assert(knob_route(6, 0) == P_NONE && knob_route(6, 1) == P_NONE);        /* PRESETS: kept for presets */
    assert(knob_route(2, 1) == P_CUTOFF);                                    /* FX changes only ALGORITHM */
    assert(knob_route(7, 0) == P_NONE);
}
static void fx_tap_changes_mode_but_holding_it_for_a_knob_does_not(void) {
    shift_t s = {0, 0};
    assert(!shift_step(&s, 0, 0));
    assert(!shift_step(&s, 1, 0) && !shift_step(&s, 1, 0));
    assert(shift_step(&s, 0, 0));                       /* released without a knob: a tap */
    assert(!shift_step(&s, 0, 0));
    shift_step(&s, 1, 0); shift_step(&s, 1, 1);         /* a knob turned while held */
    shift_step(&s, 1, 0);
    assert(!shift_step(&s, 0, 0));
    assert(!shift_step(&s, 0, 1));                      /* knobs without FX change nothing here */
    shift_step(&s, 1, 0);
    assert(shift_step(&s, 0, 0));
}
int main(void) {
    encoders_follow_the_panel();
    fx_tap_changes_mode_but_holding_it_for_a_knob_does_not();
    knob_covers_its_range_in_about_32_clicks();
    last_key_wins_and_nothing_sticks();
    one_long_block_does_not_shed();
    two_long_blocks_shed();
    dac_clamps();
    full_volume_and_full_signal_stay_6db_under_full_scale();
    pot_ends();
    test_garbage_ram_never_enters_update();
    test_third_boot_after_two_failures_enters_update();
    test_healthy_boot_clears_count();
    test_armed_crash_lasts_exactly_two_boots();
    test_late_crash_is_reported_as_in_loop();
    test_clock_starts_at_zero_whatever_the_counter_holds();
    test_hold();
    test_flash_part();
    puts("safety: ok");
    return 0;
}
