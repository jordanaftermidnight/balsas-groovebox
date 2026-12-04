// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include "svf.h"
#include "env.h"
#include "gb.h"
#include "parts.h"
#include "shim/floor.h"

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
    gb::Adsr e = gb::Adsr(); e.set(0.01f, 0.05f, 0.5f, 0.05f, steps);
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

// ---- voices ----
static void on(int v, int note) { gb_voice_on(v, note, 127); }
static void render(float *out, int n) {
    for (int i = 0; i < n; i += GB_BLOCK) gb_render(out + i, n - i < GB_BLOCK ? n - i : GB_BLOCK);
}
static float buf[44100];
static void fresh(gb_patch_t *p) { gb_init(); gb_default_patch(p); gb_set_patch(p); }

static void silent_before_any_note() {
    gb_patch_t p; fresh(&p); render(buf, 4410);
    for (int i = 0; i < 4410; i++) assert(buf[i] == 0.f);
    assert(gb_active() == 0);
}
static void a4_is_440hz() {
    gb_patch_t p; fresh(&p); p.cutoff = 127; p.resonance = 0; p.fenv_amount = 0; gb_set_patch(&p);
    on(0, 69); render(buf, 44100);
    int up = 0;
    for (int i = 1; i < 44100; i++) up += buf[i - 1] < 0.f && buf[i] >= 0.f;
    assert(up >= 438 && up <= 442); assert(gb_active() == 1);
}
static void note_off_returns_to_silence() {
    gb_patch_t p; fresh(&p); on(0, 60); render(buf, 4410); gb_voice_off(0); render(buf, 44100);
    for (int i = 22050; i < 44100; i++) assert(std::fabs(buf[i]) < 1e-4f);
    assert(gb_active() == 0);
}
static float hp_rms(const float *x, int from, int n) {
    float lp = 0.f, s = 0.f;
    const float c = 1.f - std::exp(-TAU * 2000.f / SR);
    for (int i = 0; i < from + n; i++) {
        lp += c * (x[i] - lp);
        if (i >= from) s += (x[i] - lp) * (x[i] - lp);
    }
    return std::sqrt(s / (float)n);
}
static void filter_envelope_opens_then_closes() {
    gb_patch_t p; fresh(&p); p.cutoff = 40; p.fenv_amount = 127; p.fenv_decay = 60; gb_set_patch(&p);
    on(0, 69); render(buf, 44100);
    assert(hp_rms(buf, 44, 882) > 3.f * hp_rms(buf, 22050, 882));
}
static void bad_voice_numbers_are_ignored() {
    gb_patch_t p; fresh(&p); on(-1, 60); on(GB_VOICES, 60); gb_voice_off(-1); gb_voice_off(99);
    render(buf, 4410); assert(gb_active() == 0);
    for (int i = 0; i < 4410; i++) assert(buf[i] == 0.f);
}
static void all_voices_extremes_bounded() {
    for (int v : {-999, 999, 127, 0}) {
        gb_patch_t p; fresh(&p);
        p.timbre = p.color = p.cutoff = p.mode = p.attack = p.decay = p.sustain = p.release = v;
        p.fenv_amount = p.fenv_decay = v; p.resonance = 127; gb_set_patch(&p);
        for (int i = 0; i < GB_VOICES; i++) on(i, i == 0 ? -50 : i == 1 ? 500 : 24 + i * 7);
        render(buf, 44100);
        for (int i = 0; i < 44100; i++) assert(std::isfinite(buf[i]) && std::fabs(buf[i]) <= 1.f);
    }
}
static void nan_does_not_reach_output() {
    gb_patch_t p; fresh(&p); on(0, 60); render(buf, 441);
    gb_test_poison(0); render(buf, 4410);
    float peak = 0.f;
    for (int i = 0; i < 4410; i++) { assert(std::isfinite(buf[i])); if (std::fabs(buf[i]) > peak) peak = std::fabs(buf[i]); }
    assert(peak > 0.01f);                                // the voice still plays
}
static void shim_floor_matches() {
    for (float x : {-3.5f, -1.f, -0.5f, 0.f, 0.5f, 2.f, 8388607.5f, -8388607.5f, 1e9f, -1e9f})
        assert(gb_shim::floorInline(x) == std::floor(x));
}
static void kill_silences_at_once_whatever_the_release() {
    gb_patch_t p; fresh(&p); p.release = 127; gb_set_patch(&p);
    on(0, 60); render(buf, 4410); gb_kill(0); gb_kill(-1); gb_kill(99);
    assert(gb_active() == 0);
    render(buf, 4410);
    for (int i = 0; i < 4410; i++) assert(buf[i] == 0.f);
}

// ---- parts: 0 and 1 mono (voices 0, 1), 2 poly (voices 2..5) ----
static void run(float seconds) { for (int i = 0; i < (int)(seconds * 44100.f / GB_BLOCK); i++) gb_render(buf, GB_BLOCK); }
static bool sounds(int note) { for (int v = 2; v < 6; v++) if (gb_voice_note(v) == note) return true; return false; }
static void parts_fresh(gb_patch_t *p) { fresh(p); p->release = 100; p->fenv_amount = 0; gb_set_patch(p); }

static void mono_last_note_wins_and_returns() {
    gb_patch_t p; parts_fresh(&p); p.release = 40; gb_set_patch(&p);
    gb_part_note_on(0, 60, 100); run(0.05f); gb_part_note_on(0, 64, 100); run(0.05f);
    assert(gb_voice_note(0) == 64 && gb_active() == 1);
    gb_part_note_off(0, 64); run(0.05f); assert(gb_voice_note(0) == 60);
    gb_part_note_off(0, 60); run(1.f); assert(gb_active() == 0 && gb_voice_note(0) == -1);
}
static float peak_of(int blocks) {
    float p = 0.f;
    for (int b = 0; b < blocks; b++) { gb_render(buf, GB_BLOCK); for (int i = 0; i < GB_BLOCK; i++) p = std::fabs(buf[i]) > p ? std::fabs(buf[i]) : p; }
    return p;
}
static void mono_legato_does_not_retrigger() {
    gb_patch_t p; parts_fresh(&p); p.attack = 100; p.cutoff = 127; p.resonance = 0; gb_set_patch(&p);
    gb_part_note_on(0, 57, 100); run(3.f);
    const float held = peak_of(14);
    gb_part_note_on(0, 69, 100);
    assert(peak_of(14) > 0.9f * held);                   // a retrigger would climb from low again
}
static void poly_uses_four_voices() {
    gb_patch_t p; parts_fresh(&p);
    for (int n : {60, 64, 67, 71}) gb_part_note_on(2, n, 100);
    run(0.05f);
    assert(sounds(60) && sounds(64) && sounds(67) && sounds(71));
    assert(gb_voice_note(0) == -1 && gb_voice_note(1) == -1 && gb_active() == 4);
}
static void fifth_note_takes_oldest_released_first() {
    gb_patch_t p; parts_fresh(&p);
    for (int n : {60, 64, 67, 71}) gb_part_note_on(2, n, 100);
    run(0.05f); gb_part_note_off(2, 67); gb_part_note_off(2, 64); gb_part_note_on(2, 72, 100); run(0.05f);
    assert(sounds(72) && !sounds(64) && sounds(67) && sounds(60) && sounds(71));   // 64 is the older of the released
}
static void fifth_note_never_takes_the_lowest_held() {
    gb_patch_t p; parts_fresh(&p);
    for (int n : {40, 60, 64, 67}) gb_part_note_on(2, n, 100);
    run(0.05f); gb_part_note_on(2, 72, 100); run(0.05f);
    assert(sounds(40) && sounds(72) && !sounds(60) && sounds(64) && sounds(67));
}
static float max_step(int blocks, float *last) {
    float m = 0.f;
    for (int b = 0; b < blocks; b++) {
        gb_render(buf, GB_BLOCK);
        for (int i = 0; i < GB_BLOCK; i++) { float d = std::fabs(buf[i] - *last); if (d > m) m = d; *last = buf[i]; }
    }
    return m;
}
static void taken_voice_fades_before_restart() {
    gb_patch_t p; parts_fresh(&p); p.cutoff = 50; p.resonance = 0; gb_set_patch(&p);   // a smooth signal
    for (int n : {45, 48, 52, 55}) gb_part_note_on(2, n, 127);
    run(0.2f);
    float last = 0.f; max_step(1, &last);
    const float steady = max_step(200, &last);
    for (int n : {60, 62, 64}) gb_part_note_on(2, n, 127);
    assert(max_step(8, &last) <= 1.5f * steady);
}
static void off_for_unknown_note_changes_nothing() {
    gb_patch_t p; parts_fresh(&p);
    gb_part_note_on(2, 60, 100); gb_part_note_on(0, 50, 100); run(0.05f);
    gb_part_note_off(2, 61); gb_part_note_off(0, 51); gb_part_note_off(1, 60); gb_part_note_off(5, 60);
    gb_part_note_on(9, 60, 100); run(0.5f);
    assert(sounds(60) && gb_voice_note(0) == 50 && gb_active() == 2);
    gb_part_note_off(2, 60); gb_part_note_off(2, 60); gb_part_note_on(0, 50, 0); run(3.f);   // velocity 0 = off
    assert(gb_active() == 0);
}
static void sustain_holds_then_releases() {
    gb_patch_t p; parts_fresh(&p); p.release = 30; gb_set_patch(&p);
    gb_part_sustain(2, 1); gb_part_sustain(0, 1);
    gb_part_note_on(2, 60, 100); gb_part_note_on(0, 50, 100); run(0.05f);
    gb_part_note_off(2, 60); gb_part_note_off(0, 50); run(0.5f);
    assert(gb_active() == 2);
    gb_part_sustain(2, 0); gb_part_sustain(0, 0); run(0.5f);
    assert(gb_active() == 0);
}
static void parts_have_their_own_patch() {
    gb_patch_t p; parts_fresh(&p); p.cutoff = 127; gb_part_patch(2, &p); p.cutoff = 0; gb_part_patch(0, &p);
    gb_part_note_on(0, 69, 127); run(0.1f); const float dull = peak_of(20);
    gb_panic(); gb_part_note_on(2, 69, 127); run(0.1f); const float bright = peak_of(20);
    assert(bright > 3.f * dull);
}
static void panic_is_silent_at_once() {
    gb_patch_t p; parts_fresh(&p); p.release = 127; gb_set_patch(&p);
    gb_part_sustain(2, 1);
    for (int n : {60, 64, 67}) gb_part_note_on(2, n, 100);
    gb_part_note_on(1, 40, 100); run(0.1f); gb_panic();
    assert(gb_active() == 0 && peak_of(8) == 0.f);
    gb_part_note_on(2, 60, 100); gb_part_note_off(2, 60); run(8.f);     // the pedal is up again
    assert(gb_active() == 0);
}
static int crossings() {
    int up = 0; float last = 0.f;
    for (int b = 0; b < 1378; b++) { gb_render(buf, GB_BLOCK); for (int i = 0; i < GB_BLOCK; i++) { up += last < 0.f && buf[i] >= 0.f; last = buf[i]; } }
    return up;
}
static void bend_changes_pitch() {
    gb_patch_t p; parts_fresh(&p); p.cutoff = 127; p.resonance = 0; gb_set_patch(&p);
    gb_part_note_on(2, 57, 127); run(0.2f); const int flat = crossings();
    gb_part_bend(2, 12.f); run(0.2f); const int bent = crossings();
    assert(bent > flat * 2 * 98 / 100 && bent < flat * 2 * 102 / 100);
}
static void velocity_changes_level() {
    gb_patch_t p; parts_fresh(&p);
    gb_part_note_on(2, 57, 127); run(0.2f); const float loud = peak_of(40);
    gb_panic(); gb_part_note_on(2, 57, 20); run(0.2f); const float soft = peak_of(40);
    assert(loud > 2.f * soft && soft > 0.f);
}
// a clip or a drum pad can send a note's off within the same 3 ms as its on
static void note_on_and_off_in_one_block_is_heard() {
    gb_patch_t p; fresh(&p);
    gb_part_note_on(2, 69, 127); gb_part_note_off(2, 69);
    gb_part_note_on(0, 45, 127); gb_part_note_off(0, 45);
    render(buf, 4410);
    float peak = 0.f;
    for (int i = 0; i < 4410; i++) peak = std::fabs(buf[i]) > peak ? std::fabs(buf[i]) : peak;
    assert(peak > 0.02f);
    render(buf, 44100); assert(gb_active() == 0);
}
int main() {
    note_on_and_off_in_one_block_is_heard();
    kill_silences_at_once_whatever_the_release();
    shim_floor_matches();
    lp_passes_100hz_and_cuts_8khz_at_cutoff_500();
    hp_mirrors_it();
    bp_peaks_at_cutoff();
    resonance_boosts_cutoff();
    extremes_stay_finite();
    cutoff_map_ends();
    adsr_reaches_peak_sustain_and_zero();
    silent_before_any_note();
    a4_is_440hz();
    note_off_returns_to_silence();
    filter_envelope_opens_then_closes();
    bad_voice_numbers_are_ignored();
    all_voices_extremes_bounded();
    nan_does_not_reach_output();
    mono_last_note_wins_and_returns();
    mono_legato_does_not_retrigger();
    poly_uses_four_voices();
    fifth_note_takes_oldest_released_first();
    fifth_note_never_takes_the_lowest_held();
    taken_voice_fades_before_restart();
    off_for_unknown_note_changes_nothing();
    sustain_holds_then_releases();
    parts_have_their_own_patch();
    panic_is_silent_at_once();
    bend_changes_pitch();
    velocity_changes_level();
    std::puts("engine: ok");
    return 0;
}
