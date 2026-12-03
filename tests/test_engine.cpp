// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include "svf.h"
#include "env.h"

static const float SR = 44100.f, TAU = 6.28318530718f;

// gain of the filter for a sine at hz, measured after it has settled
static float gain(float fc, float res, gb::FilterMode m, float hz) {
    gb::Svf f; f.reset(); f.set(fc, res, SR);
    float in2 = 0.f, out2 = 0.f;
    for (int i = 0; i < 22050; i++) {
        float x = std::sin(TAU * hz * (float)i / SR), y = f.tick(x, m);
        if (i >= 4410) { in2 += x * x; out2 += y * y; }
    }
    return std::sqrt(out2 / in2);
}
static void lp_passes_100hz_and_cuts_8khz_at_cutoff_500() {
    float lo = gain(500.f, 0.f, gb::LOWPASS, 100.f), hi = gain(500.f, 0.f, gb::LOWPASS, 8000.f);
    assert(lo > 0.9f && lo < 1.1f); assert(hi < 0.02f);
}
static void hp_mirrors_it() {
    float lo = gain(500.f, 0.f, gb::HIGHPASS, 20.f), hi = gain(500.f, 0.f, gb::HIGHPASS, 8000.f);
    assert(lo < 0.05f); assert(hi > 0.9f && hi < 1.1f);
}
static void bp_peaks_at_cutoff() {
    float c = gain(1000.f, 0.5f, gb::BANDPASS, 1000.f);
    assert(c > gain(1000.f, 0.5f, gb::BANDPASS, 125.f) && c > gain(1000.f, 0.5f, gb::BANDPASS, 8000.f));
}
static void resonance_boosts_cutoff() {
    assert(gain(1000.f, 1.f, gb::LOWPASS, 1000.f) > 5.f * gain(1000.f, 0.f, gb::LOWPASS, 1000.f));
}
static void extremes_stay_finite() {
    for (int m = 0; m < 3; m++)
        for (float fc : {gb::cutoffHz(0), gb::cutoffHz(127)}) {
            gb::Svf f; f.reset(); f.set(fc, 1.f, SR);
            for (int i = 0; i < 44100; i++) {
                float y = f.tick((i / 50) % 2 ? 1.f : -1.f, (gb::FilterMode)m);
                assert(std::isfinite(y) && std::fabs(y) < 50.f);
            }
        }
}
static void cutoff_map_ends() {
    assert(std::fabs(gb::cutoffHz(0) - 20.f) < 0.01f);
    assert(std::fabs(gb::cutoffHz(127) - 18000.f) < 1.f);
    for (int v = 1; v < 128; v++) assert(gb::cutoffHz(v) > gb::cutoffHz(v - 1));
}
static void adsr_reaches_peak_sustain_and_zero() {
    const float steps = 1378.f;                       // one step per 32-sample block
    gb::Adsr e; e.set(0.01f, 0.05f, 0.5f, 0.05f, steps);
    assert(!e.active());
    e.gate(true);
    float peak = 0.f, v = 0.f;
    for (int i = 0; i < (int)(0.02f * steps); i++) { v = e.step(); if (v > peak) peak = v; }
    assert(peak >= 0.99f);
    for (int i = 0; i < (int)(0.5f * steps); i++) v = e.step();
    assert(std::fabs(v - 0.5f) < 0.02f);
    e.gate(false);
    for (int i = 0; i < (int)(0.5f * steps); i++) v = e.step();
    assert(!e.active() && v == 0.f);
}
int main() {
    lp_passes_100hz_and_cuts_8khz_at_cutoff_500();
    hp_mirrors_it();
    bp_peaks_at_cutoff();
    resonance_boosts_cutoff();
    extremes_stay_finite();
    cutoff_map_ends();
    adsr_reaches_peak_sustain_and_zero();
    std::puts("engine: ok");
    return 0;
}
