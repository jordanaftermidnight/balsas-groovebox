// SPDX-License-Identifier: GPL-3.0-or-later
// The shared effects, on their own: three input buses in, wet sound added to the output.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include "fx.h"

static unsigned char mem[FX_MEM_BYTES] __attribute__((aligned(4)));
static uint8_t v[FX_COUNT];
static const int SR = 44100;

static void fresh(float seconds = 0.25f) {
    std::memset(mem, 0, sizeof mem);
    gb_fx_reset();
    gb_fx_memory(mem);
    std::memcpy(v, FX_DEFAULT, FX_COUNT);
    gb_fx_set(v);
    gb_fx_delay_seconds(seconds);
}
static void set(int id, int value) { v[id] = (uint8_t)value; gb_fx_set(v); }

enum { TO_DELAY, TO_REVERB, TO_CHORUS };
typedef float (*src_t)(int);
static float zero(int) { return 0.f; }
static float impulse(int i) { return i == 0 ? 0.8f : 0.f; }
static float burst(int i) { return i < SR / 20 ? 0.5f * std::sin(i * 6.2831853f * 440.f / SR) : 0.f; }
static float noise(int i) { return i < SR / 50 ? (std::rand() / (float)RAND_MAX - 0.5f) : 0.f; }
static float sine(int i) { return 0.5f * std::sin(i * 6.2831853f * 440.f / SR); }

// n samples of src into one bus; returns what the effects added
static std::vector<float> run(int bus, src_t src, int n) {
    std::vector<float> out(n, 0.f);
    for (int at = 0; at < n; at += GB_BLOCK) {
        float in[3][GB_BLOCK] = {{0}}, o[GB_BLOCK] = {0};
        const int m = n - at < GB_BLOCK ? n - at : GB_BLOCK;
        for (int i = 0; i < m; i++) in[bus][i] = src(at + i);
        gb_fx_process(in[0], in[1], in[2], o, m);
        for (int i = 0; i < m; i++) out[at + i] = o[i];
    }
    return out;
}
static float peak(const std::vector<float> &x, int from, int to) {
    float p = 0.f;
    for (int i = from; i < to && i < (int)x.size(); i++) {
        assert(x[i] - x[i] == 0.f);
        if (std::fabs(x[i]) > p) p = std::fabs(x[i]);
    }
    return p;
}

static void no_memory_adds_nothing() {
    gb_fx_reset();
    float in[GB_BLOCK], o[GB_BLOCK];
    for (int i = 0; i < GB_BLOCK; i++) { in[i] = 0.5f; o[i] = 0.25f; }
    gb_fx_process(in, in, in, o, GB_BLOCK);
    for (int i = 0; i < GB_BLOCK; i++) assert(o[i] == 0.25f);
    assert(!gb_fx_ringing());
}
static void echo_arrives_on_time() {
    fresh(0.25f);
    auto x = run(TO_DELAY, impulse, SR / 2);
    int at = 0;
    for (int i = 0; i < (int)x.size(); i++) if (std::fabs(x[i]) > std::fabs(x[at])) at = i;
    assert(std::abs(at - 11025) <= 2 && std::fabs(x[at]) > 0.5f);
}
static void echoes_decay_below_oscillation() {
    fresh(0.1f);
    set(FX_FEEDBACK, 100);
    auto x = run(TO_DELAY, burst, SR * 8);
    assert(peak(x, 4410 * 8, 4410 * 9) < 0.8f * peak(x, 4410, 4410 * 2));
    assert(!gb_fx_ringing());
}
static void feedback_builds_and_stays_bounded_and_dies_when_turned_down() {
    fresh(0.25f);
    set(FX_FEEDBACK, 127);
    auto x = run(TO_DELAY, burst, SR * 30);
    assert(peak(x, SR * 29, SR * 30) > 0.05f && peak(x, 0, SR * 30) <= 2.f && gb_fx_ringing());
    set(FX_FEEDBACK, 0);
    auto y = run(TO_DELAY, zero, SR * 2);
    assert(peak(y, 11025 * 2 + 64, SR * 2) < 1e-4f && !gb_fx_ringing());
}
static void silence_is_immediate() {
    fresh(0.25f);
    set(FX_FEEDBACK, 127);
    set(FX_FROM_DELAY, 127);
    set(FX_SIZE, 127);
    run(TO_DELAY, burst, SR * 3);
    run(TO_REVERB, burst, SR / 4);
    run(TO_CHORUS, burst, 512);
    gb_fx_silence();
    assert(!gb_fx_ringing());
    gb_fx_silence();                              // again: nothing to do
    auto x = run(TO_DELAY, zero, SR * 5);
    assert(peak(x, 0, SR * 5) == 0.f && !gb_fx_ringing());
    auto y = run(TO_DELAY, impulse, SR / 2);      // and it works afterwards
    assert(peak(y, 11000, 11050) > 0.5f);
}
static void a_longer_time_after_silence_brings_nothing_back() {
    fresh(0.1f);
    set(FX_FEEDBACK, 127);
    run(TO_DELAY, burst, SR * 2);
    gb_fx_silence();
    gb_fx_delay_seconds(2.5f);
    assert(peak(run(TO_DELAY, zero, SR * 6), 0, SR * 6) == 0.f);
}
static void ringing_spans_the_gap() {
    fresh(3.0f);
    set(FX_FEEDBACK, 0);
    run(TO_DELAY, impulse, SR * 29 / 10);         // 2.9 s: silent so far, the echo is still to come
    assert(gb_fx_ringing());
    auto x = run(TO_DELAY, zero, SR / 5);
    assert(peak(x, 0, SR / 5) > 0.5f);
    run(TO_DELAY, zero, SR * 7 / 2);
    assert(!gb_fx_ringing());
}
static void time_change_slides() {
    fresh(0.25f);
    set(FX_FEEDBACK, 0);
    run(TO_DELAY, sine, SR);
    gb_fx_delay_seconds(0.5f);
    auto x = run(TO_DELAY, sine, SR * 2);
    for (size_t i = 1; i < x.size(); i++) assert(std::fabs(x[i] - x[i - 1]) <= 0.2f);
}
static void energy(const std::vector<float> &x, int from, int to, float *low, float *high) {
    float lp = 0.f;
    *low = *high = 0.f;
    for (int i = from; i < to; i++) {
        lp += 0.07f * (x[i] - lp);                // split at about 500 Hz
        *low += lp * lp;
        *high += (x[i] - lp) * (x[i] - lp);
    }
}
static void filter_darkens_and_thins() {
    float low[3], high[3];
    const int tone[3] = {64, 10, 117};
    for (int k = 0; k < 3; k++) {
        std::srand(1);
        fresh(0.1f);
        set(FX_FEEDBACK, 100);
        set(FX_TONE, tone[k]);
        auto x = run(TO_DELAY, noise, SR);
        energy(x, 4410 * 4, 4410 * 5, &low[k], &high[k]);
    }
    assert(high[1] / low[1] < 0.5f * high[0] / low[0]);       // darker
    assert(high[2] / low[2] > 2.0f * high[0] / low[0]);       // thinner
}
static void reverb_tail_grows_with_size() {
    float tail[2];
    for (int k = 0; k < 2; k++) {
        std::srand(1);
        fresh();
        set(FX_SIZE, k ? 120 : 10);
        auto x = run(TO_REVERB, noise, SR * 2);
        assert(peak(x, 0, SR / 4) > 0.02f && peak(x, 0, SR * 2) <= 1.f);
        tail[k] = peak(x, SR, SR * 3 / 2);
    }
    assert(tail[1] > 4.f * tail[0]);
}
static void from_delay_feeds_the_reverb() {
    float between[2];
    for (int k = 0; k < 2; k++) {
        fresh(0.25f);
        set(FX_FEEDBACK, 0);
        set(FX_FROM_DELAY, k ? 127 : 0);
        auto x = run(TO_DELAY, burst, SR);
        between[k] = peak(x, SR * 2 / 5, SR / 2);             // after the one echo has passed
    }
    assert(between[0] < 1e-4f && between[1] > 0.005f);
}
static void reverb_not_allowed_is_dry() {
    fresh();
    gb_fx_reverb_allow(0);
    assert(peak(run(TO_REVERB, burst, SR), 0, SR) == 0.f);
    gb_fx_reverb_allow(1);
    assert(peak(run(TO_REVERB, burst, SR), 0, SR) > 0.01f);
}
static void chorus_moves() {
    fresh();
    set(FX_SPEED, 80);
    auto x = run(TO_CHORUS, sine, SR * 4);
    float lo = 1e9f, hi = 0.f;
    for (int at = SR; at + 441 <= SR * 4; at += 441) {        // what is heard: the dry sine and the chorus on it
        float e = 0.f;
        for (int i = at; i < at + 441; i++) e += (x[i] + sine(i)) * (x[i] + sine(i));
        lo = e < lo ? e : lo;
        hi = e > hi ? e : hi;
    }
    assert(hi > 2.f * lo);
}
static void levels_turn_each_effect_down() {
    const int level[3] = {FX_DELAY_LEVEL, FX_REVERB_LEVEL, FX_CHORUS_LEVEL};
    for (int bus = 0; bus < 3; bus++) {
        fresh(0.05f);
        set(level[bus], 0);
        assert(peak(run(bus, burst, SR / 2), 0, SR / 2) == 0.f);
    }
}
static float nan_in(int i) { return i == 10 ? NAN : i == 20 ? INFINITY : i < 2000 ? 0.4f : 0.f; }
static void bad_input_does_not_stay() {
    fresh(0.05f);
    set(FX_FEEDBACK, 120);
    set(FX_FROM_DELAY, 90);
    for (int bus = 0; bus < 3; bus++) peak(run(bus, nan_in, SR), 0, SR);     // peak() asserts every sample finite
}
static void settings_are_clamped() {
    fresh(100.f);
    std::memset(v, 0xFF, sizeof v);
    gb_fx_set(v);
    peak(run(TO_DELAY, burst, SR * 4), 0, SR * 4);
    gb_fx_delay_seconds(-1.f);
    peak(run(TO_DELAY, burst, SR), 0, SR);
}
static void tails_end_in_zero() {
    fresh(0.375f);
    for (int bus = 0; bus < 3; bus++) run(bus, burst, SR / 4);
    run(TO_DELAY, zero, SR * 60);
    assert(gb_fx_test_nonzero() == 0 && !gb_fx_ringing());
}

// a second core that reads a position wrong must not make the effects reach outside their memory (the build of this
// test has the address checker)
static void a_misread_position_stays_inside_the_memory() {
    for (uint32_t bad : {0x00200000u, 0xFFFFFFFFu, 132304u, 0x80000000u}) {
        fresh(0.05f);
        set(FX_FEEDBACK, 100);
        run(TO_DELAY, burst, 4096);
        gb_fx_test_positions(bad);
        auto x = run(TO_DELAY, burst, 4096);
        peak(x, 0, 4096);
    }
}

int main() {
    a_misread_position_stays_inside_the_memory();
    static_assert(FX_MEM_BYTES <= 0x54000, "the room above the app's RAM");
    no_memory_adds_nothing();
    echo_arrives_on_time();
    echoes_decay_below_oscillation();
    feedback_builds_and_stays_bounded_and_dies_when_turned_down();
    silence_is_immediate();
    a_longer_time_after_silence_brings_nothing_back();
    ringing_spans_the_gap();
    time_change_slides();
    filter_darkens_and_thins();
    reverb_tail_grows_with_size();
    from_delay_feeds_the_reverb();
    reverb_not_allowed_is_dry();
    chorus_moves();
    levels_turn_each_effect_down();
    bad_input_does_not_stay();
    settings_are_clamped();
    tails_end_in_zero();
    std::puts("fx: ok");
    return 0;
}
