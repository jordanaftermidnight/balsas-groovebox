// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/safety.h"
#include "../firmware/audio_logic.h"
#include "../firmware/midi_logic.h"
#include "../firmware/cores.h"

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
    assert(flash_part_ok(0xB36014));                                   /* UC25HQ80: units sold since autumn 2026, 1 MiB, the same commands */
    assert(!flash_part_ok(0) && !flash_part_ok(0xFFFFFF) && !flash_part_ok(0x856015) && !flash_part_ok(0xB36015));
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
static void key_events_report_each_press_and_release(void) {
    keys_t k = {0};
    uint32_t up = 99;
    assert(keys_changed(&k, 0, &up) == 0 && up == 0);
    assert(keys_changed(&k, 1u << 4, &up) == 1u << 4 && up == 0);
    assert(keys_changed(&k, 1u << 4, &up) == 0 && up == 0);
    assert(keys_changed(&k, (1u << 4) | (1u << 9) | (1u << 26), &up) == ((1u << 9) | (1u << 26)) && up == 0);
    assert(keys_changed(&k, 1u << 9, &up) == 0 && up == ((1u << 4) | (1u << 26)));
    assert(keys_changed(&k, 1u << 2, &up) == 1u << 2 && up == 1u << 9);     /* both in one step */
    assert(keys_changed(&k, 0, &up) == 0 && up == 1u << 2);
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
static int feed(midi_parser_t *p, const uint8_t *b, int n, midi_msg_t *out) {
    int got = 0;
    for (int i = 0; i < n; i++) got += midi_byte(p, b[i], &out[got]) == 1;
    return got;
}
static void running_status_and_realtime_bytes(void) {
    const uint8_t b[] = {0x90, 0x3C, 0xF8, 0x64, 0x3E, 0xFE, 0x50};
    midi_parser_t p = {0, 0, 0}; midi_msg_t m[4];
    assert(feed(&p, b, 7, m) == 2);
    assert(m[0].status == 0x90 && m[0].d1 == 60 && m[0].d2 == 100);
    assert(m[1].status == 0x90 && m[1].d1 == 62 && m[1].d2 == 80);
}
static void sysex_is_skipped_and_ends_running_status(void) {
    const uint8_t b[] = {0x90, 60, 100, 0xF0, 0x22, 0x24, 0xF7, 61, 90, 0x80, 60, 0};
    midi_parser_t p = {0, 0, 0}; midi_msg_t m[4];
    assert(feed(&p, b, 12, m) == 2 && m[0].d1 == 60 && m[1].status == 0x80);
}
static void data_without_status_is_ignored(void) {
    const uint8_t b[] = {60, 100, 61, 100, 0xF2, 1, 2, 3};
    midi_parser_t p = {0, 0, 0}; midi_msg_t m[4];
    assert(feed(&p, b, 8, m) == 0);
}
static void two_byte_messages(void) {
    const uint8_t b[] = {0xC0, 0x05, 0xD0, 0x40, 0x41};
    midi_parser_t p = {0, 0, 0}; midi_msg_t m[4];
    assert(feed(&p, b, 5, m) == 3 && m[0].status == 0xC0 && m[0].d1 == 5 && m[1].d1 == 0x40 && m[2].d1 == 0x41);
}
static void usb_packets(void) {
    midi_msg_t m;
    assert(midi_usb(0x643C9009u, &m) && m.status == 0x90 && m.d1 == 0x3C && m.d2 == 0x64);
    assert(!midi_usb(0x0000F80Fu, &m) && !midi_usb(0x2422F004u, &m) && !midi_usb(0u, &m));
}
static void channels_route(void) {
    for (int c = 0; c < 8; c++) assert(midi_part((uint8_t)c) == 2);
    assert(midi_part(10) == 0 && midi_part(11) == 1);
    assert(midi_part(8) == -1 && midi_part(9) == MIDI_DRUMS);
    for (int c = 14; c < 16; c++) assert(midi_part((uint8_t)c) == -1);   /* 13 and 14 are parts 5 and 6 */
}
static void cc_map(void) {
    assert(midi_cc_param(70) == SP_CUTOFF && midi_cc_param(71) == SP_RESONANCE && midi_cc_param(72) == SP_RELEASE);
    assert(midi_cc_param(73) == SP_ATTACK && midi_cc_param(75) == SP_TIMBRE && midi_cc_param(76) == SP_COLOR);
    assert(midi_cc_param(77) == SP_FENV && midi_cc_param(78) == SP_MODE);
    assert(midi_cc_param(74) == SP_NONE && midi_cc_param(1) == SP_NONE && midi_cc_param(64) == SP_NONE);
    assert(midi_mode_of(0) == 0 && midi_mode_of(42) == 0 && midi_mode_of(43) == 1 && midi_mode_of(86) == 2 && midi_mode_of(127) == 2);
}
/* what the instrument does with a message */
static void actions(void) {
    midi_action_t a;
    midi_msg_t on = {0x9A, 60, 100}, off0 = {0x9A, 60, 0}, off = {0x80, 61, 5}, ped = {0xB0, 64, 127}, up = {0xB0, 64, 0};
    midi_msg_t all = {0xBB, 123, 0}, bend = {0xE0, 0, 0x7F}, mid = {0xE0, 0, 0x40}, cut = {0xBA, 70, 33}, drums = {0x99, 36, 100};
    assert(midi_action(&on, &a) && a.kind == ACT_ON && a.part == 0 && a.a == 60 && a.b == 100);
    assert(midi_action(&off0, &a) && a.kind == ACT_OFF && a.a == 60);
    assert(midi_action(&off, &a) && a.kind == ACT_OFF && a.part == 2 && a.a == 61);
    assert(midi_action(&ped, &a) && a.kind == ACT_SUSTAIN && a.a == 1);
    assert(midi_action(&up, &a) && a.kind == ACT_SUSTAIN && a.a == 0);
    assert(midi_action(&all, &a) && a.kind == ACT_ALL_OFF && a.part == 1);
    assert(midi_action(&bend, &a) && a.kind == ACT_BEND && a.a > 8000);
    assert(midi_action(&mid, &a) && a.a == 0);
    assert(midi_action(&cut, &a) && a.kind == ACT_PARAM && a.part == 0 && a.a == SP_CUTOFF && a.b == 33);
    assert(midi_action(&drums, &a) && a.kind == ACT_ON && a.part == MIDI_DRUMS && a.a == 0 && a.b == 100);
}
/* more bytes than the ring holds arrived unread: only the newest ring-full exists, and the stream has a gap */
static void a_lapped_trs_ring_is_not_replayed(void) {
    midi_parser_t q = {0x90, 60, 1};
    uint32_t at = 10;
    assert(uart_window(5, 256, &at, &q) == 5 && at == 10 && q.status == 0x90 && q.have == 1);
    assert(uart_window(256, 256, &at, &q) == 256 && at == 10 && q.status == 0x90);
    assert(uart_window(1000, 256, &at, &q) == 256 && at == 754 && q.status == 0 && q.have == 0);
    midi_msg_t m;
    assert(!midi_byte(&q, 60, &m) && !midi_byte(&q, 100, &m));   /* data after the gap joins nothing */
}
/* HOME and the slot keys; keys are written here as a bit per slot (0..7) and turned into note-key bits */
static uint32_t note_keys(uint32_t slots) {
    static const int white[8] = {0, 2, 4, 6, 7, 9, 11, 12};
    uint32_t m = 0;
    for (int i = 0; i < 8; i++) if (slots & (1u << i)) m |= 1u << white[i];
    return m;
}
static int step(home_t *h, int down, uint32_t slots, uint32_t now) { int s = -1; int r = home_step(h, down, note_keys(slots), now, &s); return r * 100 + s; }
static void slot_keys_are_the_first_eight_white_keys(void) {
    static const int white[8] = {0, 2, 4, 6, 7, 9, 11, 12};
    for (int i = 0; i < 8; i++) assert(slot_of_key(white[i]) == i);
    assert(slot_of_key(1) == -1 && slot_of_key(8) == -1 && slot_of_key(14) == -1 && slot_of_key(26) == -1 && slot_of_key(-1) == -1);
    assert(slot_bits((1u << 0) | (1u << 1) | (1u << 12)) == ((1u << 0) | (1u << 7)));
}
static void home_tap_changes_view(void) {
    home_t h = {0};
    assert(step(&h, 0, 0, 0) == HOME_NONE * 100 - 1);
    assert(step(&h, 1, 0, 1000) == -1);
    assert(step(&h, 0, 0, 1399) == HOME_TAP * 100 - 1);
}
static void long_home_without_key_does_nothing(void) {
    home_t h = {0};
    step(&h, 1, 0, 1000);
    assert(step(&h, 0, 0, 1401) == -1);
}
// a quick press only goes home or cancels: the set view waits until HOME is kept down, or a set key is used
static void home_press_shows_the_sets_only_when_kept_down(void) {
    home_t h = {0};
    assert(!home_showing(&h, 0));
    step(&h, 1, 0, 1000);
    assert(!home_showing(&h, 1000) && !home_showing(&h, 1399));
    assert(home_showing(&h, 1400) && home_showing(&h, 9000));
    step(&h, 0, 0, 9100);
    assert(!home_showing(&h, 9100));
    step(&h, 1, 0, 10000);
    step(&h, 1, 1u << 1, 10050);                          /* a set key straight away */
    assert(home_showing(&h, 10050));
    step(&h, 0, 0, 10100);
    assert(!home_showing(&h, 10100));
}
static void home_key_loads_on_press_and_never_saves(void) {
    home_t h = {0};
    step(&h, 1, 0, 1000);
    assert(step(&h, 1, 1u << 3, 1100) == HOME_LOAD * 100 + 3);
    for (uint32_t t = 1200; t < 20000; t += 100) assert(step(&h, 1, 1u << 3, t) == -1);   /* held for ever: nothing more */
    assert(step(&h, 1, 0, 20100) == -1);
    assert(step(&h, 1, 1u << 5, 20200) == HOME_LOAD * 100 + 5);                           /* another one */
    assert(step(&h, 0, 0, 20300) == -1);                                                  /* not also a tap */
}
static void releasing_home_ends_it(void) {
    home_t h = {0};
    step(&h, 1, 0, 1000);
    step(&h, 1, 1u << 2, 1100);
    assert(step(&h, 0, 1u << 2, 1200) == -1);
    assert(step(&h, 0, 0, 1300) == -1);
    assert(step(&h, 1, 0, 2000) == -1 && step(&h, 0, 0, 2100) == HOME_TAP * 100 - 1);   /* and it recovers */
}
/* a note being played when HOME goes down is not a choice: it must never load */
static void a_key_already_held_is_not_a_slot_key(void) {
    home_t h = {0};
    step(&h, 0, 1u << 2, 500);                           /* playing */
    assert(step(&h, 1, 1u << 2, 1000) == -1);
    assert(step(&h, 1, 1u << 2, 9000) == -1);
    assert(step(&h, 1, 0, 9100) == -1);
    assert(step(&h, 1, 1u << 2, 9200) == HOME_LOAD * 100 + 2);   /* pressed again, now with HOME down */
}
static void midi_channel_10_plays_drum_lanes(void) {
    midi_action_t a;
    for (int n = 36; n <= 43; n++) {
        midi_msg_t m = {0x99, (uint8_t)n, 90};
        assert(midi_action(&m, &a) && a.kind == ACT_ON && a.part == MIDI_DRUMS && a.a == n - 36 && a.b == 90);
    }
    midi_msg_t low = {0x99, 35, 90}, high = {0x99, 44, 90}, off = {0x89, 36, 0}, vel0 = {0x99, 36, 0}, cc = {0xB9, 70, 5};
    assert(!midi_action(&low, &a) && !midi_action(&high, &a));
    assert(!midi_action(&off, &a) && !midi_action(&vel0, &a) && !midi_action(&cc, &a));   /* hits play to their end */
}
/* drum knobs: K1..K4 are encoders 2..5; SEL held gives the second layer */
static void drum_knobs_and_their_sel_layer(void) {
    assert(drum_route(2, 0) == D_LEVEL && drum_route(3, 0) == D_TUNE && drum_route(4, 0) == D_DECAY && drum_route(5, 0) == D_FILTER);
    assert(drum_route(2, 1) == D_DRIVE && drum_route(3, 1) == D_SWEEP && drum_route(4, 1) == D_CRUNCH && drum_route(5, 1) == D_SEND);
    for (uint32_t e = 0; e < 8; e++)
        if (e < 2 || e > 5) assert(drum_route(e, 0) == D_NONE && drum_route(e, 1) == D_NONE);
}
static void channels_13_and_14_reach_the_new_parts(void) {
    assert(MIDI_DRUMS == 5 && midi_part(12) == 3 && midi_part(13) == 4 && midi_part(14) == -1);
    assert(midi_part(0) == 2 && midi_part(7) == 2 && midi_part(9) == MIDI_DRUMS && midi_part(10) == 0 && midi_part(11) == 1);
}
// the second core reads a known pattern on every job: 64 words a time, all of it in 16 jobs
static uint32_t pattern_[CHECK_WORDS];
static void check_passes_a_whole_pattern_and_covers_it_in_16_steps(void) {
    uint32_t at = 0, wrong = 0;
    check_fill(pattern_);
    for (int i = 0; i < 16; i++) wrong += check_step(pattern_, &at);
    assert(wrong == 0 && at == CHECK_WORDS);
    for (int i = 0; i < 40; i++) assert(check_step(pattern_, &at) == 0);
}
static void one_wrong_word_is_found_within_16_steps(void) {
    for (uint32_t spot = 0; spot < CHECK_WORDS; spot += 97) {
        uint32_t at = 321, wrong = 0;
        check_fill(pattern_);
        pattern_[spot] ^= 0x00200000u;                    /* the reported misread */
        for (int i = 0; i < 16; i++) wrong += check_step(pattern_, &at);
        assert(wrong >= 1);
    }
}
// the misread reported on these chips gives 0x00200000 where RAM holds 0: the pattern must hold plenty of zeros, in
// every step's stretch of it
static void every_step_reads_zero_words(void) {
    check_fill(pattern_);
    for (uint32_t from = 0; from < CHECK_WORDS; from += CHECK_STEP) {
        uint32_t zeros = 0;
        for (uint32_t i = from; i < from + CHECK_STEP; i++) zeros += pattern_[i] == 0;
        assert(zeros >= CHECK_STEP / 2);
    }
}
// When a slice loses the second core's work, the output must not jump: it glides to silence and fades back in
static void a_lost_slice_is_mended_without_a_click(void) {
    static float out[32], all[32 * 40];
    mend_t m = {0};
    float usual = 0.f, worst = 0.f;
    for (int s = 0; s < 40; s++) {
        for (int i = 0; i < 32; i++) out[i] = 0.5f * (float)sin((s * 32 + i) * 0.0627);
        const float was = out[7];
        if (s == 10) for (int i = 0; i < 32; i++) out[i] *= 0.3f;   // what is left without the lost work
        mend_slice(&m, out, 32, s == 10);
        if (s < 10 || s > 10 + MEND_SLICES) assert(out[7] == was);   // untouched before and after
        for (int i = 0; i < 32; i++) all[s * 32 + i] = out[i];
    }
    for (int i = 1; i < 32 * 10; i++) usual = fabsf(all[i] - all[i - 1]) > usual ? fabsf(all[i] - all[i - 1]) : usual;
    for (int i = 1; i < 32 * 40; i++) worst = fabsf(all[i] - all[i - 1]) > worst ? fabsf(all[i] - all[i - 1]) : worst;
    assert(worst <= usual + 0.5f / 32.f + 1e-4f);
    assert(all[32 * 11 - 1] == 0.f);                                  // the lost slice ends in silence
}
// a new build must get both cores again even if the last one gave one up
static void a_new_build_has_a_new_id(void) {
    uint32_t a = cores_build_id("Dec  5 2026 22:10:01"), b = cores_build_id("Dec  5 2026 22:10:02");
    assert(a != b && a == cores_build_id("Dec  5 2026 22:10:01") && a != 0);
}
// the screen says what actually brings the second core back
static void the_notice_says_how_to_get_both_cores_back(void) {
    assert(cores_notice(1, 1, 0) == NULL && cores_notice(1, 1, 4) == NULL);
    assert(!strcmp(cores_notice(1, 0, 0), "ONE CORE: RESTART   "));      /* only held (an update given up) */
    for (int why = 1; why <= 5; why++) assert(!strcmp(cores_notice(1, 0, why), "ONE CORE: POWER OFF "));
    /* the first screen is built before the second core is started: nothing to say yet */
    assert(cores_notice(0, 0, 0) == NULL);
}
// the middle (64) is "off" or "as sampled" for several settings: turning must be able to land on it from anywhere
static void a_knob_stops_at_the_middle_on_the_way_past(void) {
    const int from[5] = {127, 0, 90, 41, 126};
    for (int k = 0; k < 5; k++) {
        const int dir = from[k] > 64 ? -1 : 1;
        int v = from[k], hit = 0;
        for (int i = 0; i < 40; i++) { v = knob_apply(v, dir); hit |= v == 64; }
        assert(hit);
    }
    assert(knob_apply(64, -1) == 60 && knob_apply(64, 1) == 68 && knob_apply(127, -1) == 123);
    assert(knob_apply(90, -8) == 64);                        /* a quick turn rests there too */
    assert(knob_apply(90, -20) == 10);                       /* a real spin goes past */
}
static void realtime_start_continue_stop_are_told_apart(void) {
    midi_parser_t p = {0, 0, 0}; midi_msg_t m;
    assert(midi_byte(&p, 0xF8, &m) == 2 && midi_byte(&p, 0xFA, &m) == 3 && midi_byte(&p, 0xFB, &m) == 4 && midi_byte(&p, 0xFC, &m) == 5);
    assert(midi_byte(&p, 0xFE, &m) == 0 && midi_byte(&p, 0xFF, &m) == 0);
    p.status = 0x90;
    assert(midi_byte(&p, 0xFC, &m) == 5 && p.status == 0x90);              // in the middle of a message: running status untouched
    assert(midi_usb_realtime(0x0000F80Fu) == 2 && midi_usb_realtime(0x0000FA0Fu) == 3 && midi_usb_realtime(0x0000FB0Fu) == 4);
    assert(midi_usb_realtime(0x0000FC0Fu) == 5 && midi_usb_realtime(0x0000FE0Fu) == 0 && midi_usb_realtime(0x0000FC0Bu) == 0);
    assert(midi_usb_realtime(0x9090FA09u) == 0);                           // a note on, not a real time byte
}
/* sync 0 OWN, 1 CLOCK, 2 CLOCK + START (SYNC_* in store.h): Push's start and stop drive PLAY only in the last, from the input that leads the clock */
static void transport_follows_push_only_when_asked(void) {
    enum { START = 3, CONT = 4, STOP = 5 };
    for (int sync = 0; sync <= 2; sync++)
        for (int code = START; code <= STOP; code++)
            assert((midi_transport(sync, 1, 1, 1, code, code == STOP) != 0) == (sync == 2));
    assert(midi_transport(2, 1, 1, 1, START, 0) == 1 && midi_transport(2, 1, 1, 1, CONT, 0) == 1);
    assert(midi_transport(2, 1, 1, 1, START, 1) == 3);            // started again while running: from the top
    assert(midi_transport(2, 1, 1, 1, CONT, 1) == 0);             // continue while running: nothing
    assert(midi_transport(2, 1, 1, 1, STOP, 1) == 2 && midi_transport(2, 1, 1, 1, STOP, 0) == 0);
    assert(midi_transport(2, 1, 1, 2, START, 0) == 0);            // the other input does not lead: ignored
    assert(midi_transport(2, 0, 0, 2, START, 0) == 1);            // no clock yet: a start still starts
    assert(midi_transport(2, 1, 1, 1, 2, 0) == 0 && midi_transport(2, 1, 1, 1, 9, 0) == 0);
}
int main(void) {
    realtime_start_continue_stop_are_told_apart();
    transport_follows_push_only_when_asked();
    a_knob_stops_at_the_middle_on_the_way_past();
    a_new_build_has_a_new_id();
    the_notice_says_how_to_get_both_cores_back();
    check_passes_a_whole_pattern_and_covers_it_in_16_steps();
    one_wrong_word_is_found_within_16_steps();
    every_step_reads_zero_words();
    a_lost_slice_is_mended_without_a_click();
    channels_13_and_14_reach_the_new_parts();
    drum_knobs_and_their_sel_layer();
    midi_channel_10_plays_drum_lanes();
    a_key_already_held_is_not_a_slot_key();
    slot_keys_are_the_first_eight_white_keys();
    home_tap_changes_view();
    home_press_shows_the_sets_only_when_kept_down();
    home_key_loads_on_press_and_never_saves();
    releasing_home_ends_it();
    long_home_without_key_does_nothing();
    a_lapped_trs_ring_is_not_replayed();
    running_status_and_realtime_bytes();
    sysex_is_skipped_and_ends_running_status();
    data_without_status_is_ignored();
    two_byte_messages();
    usb_packets();
    channels_route();
    cc_map();
    actions();
    knob_covers_its_range_in_about_32_clicks();
    key_events_report_each_press_and_release();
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
