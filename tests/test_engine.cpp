// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include "svf.h"
#include "env.h"
#include "lfo.h"
#include <string.h>
#include "gb.h"
#include "parts.h"
#include "drums.h"
#include "fx.h"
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

// ---- LFO, pitch settings, voice mode ----
static float other[44100];
static int ups(const float *b, int n) { int u = 0; for (int i = 1; i < n; i++) u += b[i - 1] < 0.f && b[i] >= 0.f; return u; }
static gb_patch_t open_patch() { gb_patch_t p; fresh(&p); p.cutoff = 127; p.resonance = 0; p.fenv_amount = 0; p.sustain = 127; gb_set_patch(&p); return p; }
static void take(const gb_patch_t &p, float *into) {      // one second of a held A3 from a fresh engine
    gb_init(); gb_set_patch(&p); on(0, 57); render(into, 44100);
}
static void depth_zero_renders_as_before() {
    gb_patch_t p; fresh(&p); take(p, buf);
    p.lfo_wave = 2; p.lfo_speed = 127; p.lfo_target = 0; p.lfo_depth = 0; take(p, other);
    assert(!memcmp(buf, other, sizeof buf));
}
static void lfo_waves_stay_in_range_and_run_at_speed() {
    const float steps = SR / GB_BLOCK;
    for (int wave = 0; wave < 4; wave++) {
        gb::Lfo l = gb::Lfo();
        int up = 0, changes = 0; float last = 0.f;
        for (int i = 0; i < (int)(10.f * steps); i++) {
            const float v = l.step(wave, 2.f, steps);
            assert(v >= -1.f && v <= 1.f);
            if (i) { up += last <= 0.f && v > 0.f; changes += v != last; }
            last = v;
        }
        if (wave < 3) assert(up >= 19 && up <= 21);
        else assert(changes >= 19 && changes <= 21);
    }
}
static void lfo_pitch_moves_frequency() {
    gb_patch_t p = open_patch(); take(p, buf);
    p.lfo_wave = 2; p.lfo_speed = 0; p.lfo_target = 0; p.lfo_depth = 127; take(p, other);   // square: +12 for 10 s
    const int flat = ups(buf, 44100), up = ups(other, 44100);
    assert(up > flat * 195 / 100 && up < flat * 205 / 100);
}
static void lfo_volume_reaches_silence() {
    gb_patch_t p = open_patch(); p.lfo_wave = 2; p.lfo_speed = 64; p.lfo_target = 3; p.lfo_depth = 127; take(p, buf);
    float lo = 1.f, hi = 0.f;
    for (int w = 4410; w + 882 <= 44100; w += 882) {
        float peak = 0.f;
        for (int i = 0; i < 882; i++) peak = std::fabs(buf[w + i]) > peak ? std::fabs(buf[w + i]) : peak;
        lo = peak < lo ? peak : lo; hi = peak > hi ? peak : hi;
    }
    assert(lo < 0.001f && hi > 0.05f);
}
static void lfo_cutoff_and_timbre_change_the_sound() {
    for (int target = 1; target <= 2; target++) {
        gb_patch_t p; fresh(&p); p.cutoff = 60; p.fenv_amount = 0; take(p, buf);
        p.lfo_speed = 90; p.lfo_target = target; p.lfo_depth = 127; take(p, other);
        assert(memcmp(buf, other, sizeof buf));
    }
}
static void octave_and_tune_transpose() {
    gb_patch_t p = open_patch(); take(p, buf); const int flat = ups(buf, 44100);
    p.octave = 4; take(p, other);
    assert(ups(other, 44100) > flat * 196 / 100 && ups(other, 44100) < flat * 204 / 100);
    p.octave = 3; p.tune = 0; take(p, other);
    assert(ups(other, 44100) > flat * 49 / 100 && ups(other, 44100) < flat * 51 / 100);
}
static void glide_slows_legato() {
    for (int glide : {127, 0}) {
        gb_patch_t p = open_patch(); p.glide = glide; gb_set_patch(&p);
        gb_part_note_on(0, 57, 100); run(0.2f); gb_part_note_on(0, 69, 100); run(0.1f);
        const float left = 69.f - gb_test_pitch(0);
        if (glide) assert(left > 6.f); else assert(std::fabs(left) < 0.1f);
    }
}
static void poly_part_in_mono_plays_one_voice() {
    gb_patch_t p = open_patch(); p.mono = 1; gb_set_patch(&p);
    gb_part_note_on(2, 60, 100); run(0.05f); gb_part_note_on(2, 67, 100); run(0.05f);
    assert(gb_active() == 1 && gb_voice_note(2) == 67);
    gb_part_note_off(2, 67); run(0.05f); assert(gb_voice_note(2) == 60);
    gb_panic();                                             // the mode survives a panic
    gb_part_note_on(2, 60, 100); gb_part_note_on(2, 67, 100); run(0.05f); assert(gb_active() == 1);
}
static void switching_voice_mode_releases_held_notes() {
    for (int to : {1, 0}) {
        gb_patch_t p = open_patch(); p.mono = !to; gb_set_patch(&p);
        for (int n : {60, 64, 67}) gb_part_note_on(2, n, 100);
        run(0.05f);
        p.mono = to; gb_part_patch(2, &p); run(5.f);
        assert(gb_active() == 0);
    }
}
static void extremes_with_lfo_stay_bounded() {
    for (int top = 0; top < 2; top++)
        for (int target = 0; target < 4; target++)
            for (int wave = 0; wave < 4; wave++) {
                gb_patch_t p;
                gb_init();
                int *f = &p.timbre;
                for (int i = 0; i < (int)(sizeof p / sizeof(int)); i++) f[i] = top ? 1000 : -1000;
                p.lfo_target = target; p.lfo_wave = wave;
                if (!top) { p.attack = 0; p.sustain = 127; p.cutoff = 127; p.lfo_depth = 127; p.lfo_speed = 127; }
                gb_set_patch(&p);
                for (int v = 0; v < GB_VOICES; v++) on(v, top ? 127 : 0);
                render(buf, 8820);
                for (int i = 0; i < 8820; i++) assert(buf[i] - buf[i] == 0.f && std::fabs(buf[i]) <= 1.f);
            }
}
// a held wheel follows the range, and a panic centres it
static void wheel_follows_the_bend_range() {
    gb_patch_t p = open_patch(); gb_set_patch(&p);
    gb_part_note_on(2, 57, 127); run(0.2f); const int flat = crossings();
    gb_part_wheel(2, 1.f); run(0.2f); const int two = crossings();
    assert(two > flat * 110 / 100 && two < flat * 115 / 100);          // 2 semitones: x1.12
    p.bend = 12; gb_part_patch(2, &p); run(0.2f); const int octave = crossings();
    assert(octave > flat * 196 / 100 && octave < flat * 204 / 100);
    gb_panic(); gb_part_note_on(2, 57, 127); run(0.2f); const int after = crossings();
    assert(after > flat * 98 / 100 && after < flat * 102 / 100);
}
// level: 64 is the loudness as before, 127 about four times (12 dB up), 0 silent
static float loudness_at(int level) {
    gb_patch_t p = open_patch(); p.level = level; take(p, other);
    float peak = 0.f;
    for (int i = 22050; i < 44100; i++) peak = std::fabs(other[i]) > peak ? std::fabs(other[i]) : peak;
    return peak;
}
static void level_scales_loudness() {
    gb_patch_t d; gb_default_patch(&d); assert(d.level == 64);
    const float quiet = loudness_at(32), same = loudness_at(64), loud = loudness_at(127);
    assert(loudness_at(0) == 0.f);
    assert(quiet > same * 0.23f && quiet < same * 0.27f);
    assert(loud > same * 3.0f && loud < same * 4.1f);
}

// ---- parts 5 and 6 (numbers 3 and 4): wavetable and Bytebeat ----
#include "vf/wavetable.h"
static const uint32_t bank_words[] = {
#include "wavebank.inc"
};
static void wavebank_matches_balsas() {
    static vf::TableBank b; b.build();
    assert(sizeof bank_words == sizeof b && !memcmp(bank_words, &b, sizeof b));
}
static void five_parts_have_their_voices() {
    assert(GB_PARTS == 5);
    const int want[5] = {0, 1, 2, 6, 7};
    for (int p = 0; p < 5; p++) {
        open_patch();
        assert(gb_part_voice(p) == want[p]);
        gb_part_note_on(p, 60, 100); run(0.01f);
        assert(gb_voice_active(want[p]) && gb_active() == 1);
    }
}
static void part_take(int part, int note, int timbre, float *into) {   // one second of one part
    gb_patch_t p = open_patch(); gb_init(); p.timbre = timbre; gb_set_patch(&p);
    gb_part_note_on(part, note, 127); render(into, 44100);
}
static void wavetable_part_follows_pitch_and_position() {
    part_take(3, 57, 0, buf); const int low = ups(buf, 44100);
    part_take(3, 69, 0, other); const int high = ups(other, 44100);
    assert(low > 150 && high > low * 194 / 100 && high < low * 206 / 100);
    part_take(3, 57, 127, other);
    assert(memcmp(buf, other, sizeof buf));
}
static void bytebeat_part_sounds_and_follows_formula() {
    part_take(4, 57, 0, buf); part_take(4, 57, 127, other);
    float a = 0.f, b = 0.f;
    for (int i = 0; i < 44100; i++) { a = std::fabs(buf[i]) > a ? std::fabs(buf[i]) : a; b = std::fabs(other[i]) > b ? std::fabs(other[i]) : b; }
    assert(a > 0.02f && b > 0.02f && memcmp(buf, other, sizeof buf));
    part_take(0, 57, 0, other);                                   // and it is not the Analog shape
    assert(memcmp(buf, other, sizeof buf));
}
static void new_parts_are_mono_legato() {
    for (int part = 3; part <= 4; part++) {
        open_patch();
        gb_part_note_on(part, 60, 100); run(0.05f); gb_part_note_on(part, 67, 100); run(0.05f);
        assert(gb_active() == 1 && gb_voice_note(gb_part_voice(part)) == 67);
        gb_part_note_off(part, 67); run(0.05f); assert(gb_voice_note(gb_part_voice(part)) == 60);
        gb_part_note_off(part, 60); run(1.f); assert(gb_active() == 0);
    }
}
static void new_parts_extremes_stay_bounded_and_end() {
    for (int top = 0; top < 2; top++)
        for (int target = 0; target < 4; target++) {
            gb_patch_t p;
            gb_init();
            int *f = &p.timbre;
            for (int i = 0; i < (int)(sizeof p / sizeof(int)); i++) f[i] = top ? 1000 : -1000;
            p.lfo_target = target; p.release = 10;
            if (!top) { p.attack = 0; p.sustain = 127; p.cutoff = 127; p.level = 127; }
            gb_set_patch(&p);
            gb_part_note_on(3, top ? 127 : 0, 127); gb_part_note_on(4, top ? 127 : 0, 127);
            render(buf, 8820);
            for (int i = 0; i < 8820; i++) assert(buf[i] - buf[i] == 0.f && std::fabs(buf[i]) <= 1.f);
            gb_part_note_off(3, top ? 127 : 0); gb_part_note_off(4, top ? 127 : 0); run(1.f);
            assert(gb_active() == 0);
        }
}
static void all_parts_keep_their_voices() {
    open_patch();
    gb_part_note_on(0, 40, 100); gb_part_note_on(1, 47, 100);
    for (int n : {60, 64, 67, 71, 74, 77}) gb_part_note_on(2, n, 100);
    gb_part_note_on(3, 50, 100); gb_part_note_on(4, 55, 100); run(0.1f);
    assert(gb_active() == 8 && gb_voice_note(6) == 50 && gb_voice_note(7) == 55);
}

// ---- shapes on parts 2 to 4, the table sine, the Bytebeat cap ----
#include "sine.h"
static void shape_take(int part, int shape, int note, float *into) {
    gb_patch_t p = open_patch(); gb_init(); p.shape = shape; p.timbre = 64; gb_set_patch(&p);
    gb_part_note_on(part, note, 127); render(into, 44100);
}
static void six_shapes_sound_and_differ() {
    static float all[6][4410];
    for (int s = 0; s < 6; s++) {
        shape_take(0, s, 57, buf);
        float peak = 0.f;
        for (int i = 0; i < 44100; i++) { assert(std::fabs(buf[i]) <= 1.f); peak = std::fabs(buf[i]) > peak ? std::fabs(buf[i]) : peak; }
        assert(peak > 0.02f);
        memcpy(all[s], buf + 22050, sizeof all[s]);
        for (int t = 0; t < s; t++) assert(memcmp(all[s], all[t], sizeof all[s]));
    }
}
static void shape_is_ignored_on_parts_5_and_6() {
    for (int part = 3; part <= 4; part++) {
        shape_take(part, 0, 57, buf); shape_take(part, 5, 57, other);
        assert(!memcmp(buf, other, sizeof buf));
    }
}
static void changing_shape_while_sounding_stays_bounded() {
    gb_patch_t p = open_patch(); p.resonance = 127; p.timbre = 127; p.color = 127;
    for (int n : {24, 60, 96}) {
        gb_init(); gb_set_patch(&p); gb_part_note_on(2, n, 127);
        for (int k = 0; k < 120; k++) {
            p.shape = (k * 5 + k / 7) % 6; gb_part_patch(2, &p); render(buf, 441);
            for (int i = 0; i < 441; i++) assert(buf[i] - buf[i] == 0.f && std::fabs(buf[i]) <= 1.f);
        }
    }
    p.shape = 99; gb_set_patch(&p); render(buf, 441);                 // out of range: clamped
}
static void table_sine_matches_within_1e4() {
    gb_init();
    for (int i = -100000; i <= 100000; i++) {
        const float x = (float)i * 0.001f;
        assert(std::fabs(gb_table_sin(x) - std::sin(x)) < 1e-4f);
    }
}
static void bytebeat_pitch_stops_at_4000() {
    // note 108 is 4186 Hz, 127 is 12544 Hz: both play at 4000
    shape_take(4, 0, 108, buf); shape_take(4, 0, 127, other);
    assert(!memcmp(buf, other, sizeof buf));
    shape_take(4, 0, 96, other);                                      // 2093 Hz: under the cap
    assert(memcmp(buf, other, sizeof buf));
}

// ---- two cores: the render in three parts ----
static void load_up() {
    gb_init();
    for (int n : {60, 64, 67, 71}) gb_part_note_on(2, n, 100);
    gb_part_note_on(0, 40, 100); gb_part_note_on(1, 47, 100); gb_part_note_on(3, 50, 100); gb_part_note_on(4, 55, 100);
}
static void split_slice(float *out) {                     // in the order the two cores work
    float other[GB_BLOCK], wet[GB_BLOCK];
    gb_render_lfo();
    gb_render_effects(wet, GB_BLOCK);
    gb_render_voices(other, GB_BLOCK, 1);
    gb_render_voices(out, GB_BLOCK, 0);
    gb_render_finish(out, other, wet, GB_BLOCK);
}
static float whole_[8832], split_[8832];
static void both(void (*events)(int slice)) {
    for (int pass = 0; pass < 2; pass++) {
        load_up();
        for (int k = 0; k < 276; k++) {
            if (events) events(k);
            float *to = (pass ? split_ : whole_) + k * GB_BLOCK;
            if (pass) split_slice(to); else gb_render(to, GB_BLOCK);
        }
    }
    for (int i = 0; i < 8832; i++) assert(std::fabs(whole_[i] - split_[i]) < 1e-5f);
}
static void split_render_matches_whole() { both(nullptr); }
static void busy_events(int k) {
    if (k % 17 == 3) gb_part_note_on(2, 48 + k % 30, 100);          // steals
    if (k % 23 == 5) { gb_part_note_off(0, 40); gb_part_note_off(3, 50); }
    if (k % 41 == 7) { gb_part_note_on(0, 40, 90); gb_part_note_on(3, 50, 90); }
    if (k == 200) gb_part_all_off(2);
}
static void split_with_steals_and_endings_matches_whole() { both(busy_events); }
static void sounding_voices_are_dealt_evenly() {
    load_up();
    for (int k = 0; k < 40; k++) {
        if (k == 10) gb_part_note_off(0, 40);
        if (k == 20) gb_kill(3);
        float out[GB_BLOCK];
        gb_render_lfo();
        int count[2] = {0, 0};
        for (int v = 0; v < GB_VOICES; v++) {
            const int s = gb_test_share(v);
            if (gb_voice_active(v)) { assert(s == 0 || s == 1); count[s]++; }
        }
        assert(count[0] - count[1] <= 1 && count[1] - count[0] <= 1);
        assert(gb_test_share(8) == -1 && gb_test_share(11) == -1);      // silent voices belong to neither
        gb_render_voices(out, GB_BLOCK, -1);
        gb_render_finish(out, nullptr, nullptr, GB_BLOCK);
    }
}
static void a_missing_share_stays_bounded() {
    load_up();
    for (int k = 0; k < 200; k++) {
        float out[GB_BLOCK];
        gb_render_lfo();
        gb_render_voices(out, GB_BLOCK, 0);                             // the other half never arrives
        gb_render_finish(out, nullptr, nullptr, GB_BLOCK);
        for (int i = 0; i < GB_BLOCK; i++) assert(out[i] - out[i] == 0.f && std::fabs(out[i]) <= 1.f);
    }
}
// ---- sends into the shared effects ----
static unsigned char fx_mem[FX_MEM_BYTES] __attribute__((aligned(4)));
static void with_effects(float seconds) {                 // after gb_init, which forgets them
    memset(fx_mem, 0, sizeof fx_mem);
    gb_fx_memory(fx_mem);
    uint8_t v[FX_COUNT];
    memcpy(v, FX_DEFAULT, FX_COUNT);
    v[FX_FEEDBACK] = 0;
    gb_fx_set(v);
    gb_fx_delay_seconds(seconds);
}
static void part_sends(int part, int d, int r, int c) {
    gb_patch_t p;
    gb_default_patch(&p);
    p.send_delay = d; p.send_reverb = r; p.send_chorus = c;
    gb_part_patch(part, &p);
}
static float run_[44100];
static void slices(float *to, int from, int count) {
    for (int k = from; k < from + count; k++) gb_render(to + k * GB_BLOCK, GB_BLOCK);
}
static void dry_is_identical() {
    static float a[8832], b[8832];
    for (int pass = 0; pass < 2; pass++) {
        gb_init();
        if (pass) with_effects(0.05f);
        for (int n : {60, 64, 67}) gb_part_note_on(2, n, 100);
        gb_part_note_on(0, 40, 100);
        slices(pass ? b : a, 0, 276);
    }
    assert(!memcmp(a, b, sizeof a));
}
// both parts play, part 0 sends: what comes back is exactly what part 0 alone would send back
static void echo_of(float *to, int which) {                       // 1 part 0, 2 part 1, 3 both
    gb_init();
    with_effects(0.5f);
    part_sends(0, 127, 0, 0);
    part_sends(1, 0, 0, 0);
    if (which & 1) gb_part_note_on(0, 57, 100);
    if (which & 2) gb_part_note_on(1, 64, 100);
    slices(to, 0, 138);
    gb_part_note_off(0, 57);
    gb_part_note_off(1, 64);
    slices(to, 138, 1240);                                        // 0.9 s in all
}
static void part_send_echoes_only_that_part() {
    static float both_[44100], one[44100], other[44100];
    echo_of(both_, 3); echo_of(one, 1); echo_of(other, 2);
    float heard = 0.f;
    for (int i = 23000; i < 26000; i++) {
        assert(std::fabs(both_[i] - one[i]) < 1e-3f && std::fabs(other[i]) < 1e-3f);
        heard = std::fabs(one[i]) > heard ? std::fabs(one[i]) : heard;
    }
    assert(heard > 0.05f);
}
static void sends_on_split_render_matches_whole() {
    for (int pass = 0; pass < 2; pass++) {
        load_up();
        with_effects(0.03f);
        for (int p = 0; p < GB_PARTS; p++) part_sends(p, 100, 90, 80);
        for (int n : {60, 64, 67, 71}) gb_part_note_on(2, n, 100);
        for (int k = 0; k < 276; k++) {
            float *to = (pass ? split_ : whole_) + k * GB_BLOCK;
            if (pass) split_slice(to); else gb_render(to, GB_BLOCK);
        }
    }
    for (int i = 0; i < 8832; i++) assert(std::fabs(whole_[i] - split_[i]) < 1e-4f);
}
static void everything_up_stays_within_the_limit() {
    gb_init();
    with_effects(0.1f);
    uint8_t v[FX_COUNT];
    for (int i = 0; i < FX_COUNT; i++) v[i] = FX_MAX[i];
    gb_fx_set(v);
    gb_patch_t p;
    gb_default_patch(&p);
    p.send_delay = p.send_reverb = p.send_chorus = 127;
    p.level = 127; p.resonance = 127;
    gb_set_patch(&p);
    for (int i = 0; i < GB_VOICES; i++) gb_voice_on(i, 36 + i * 3, 127);
    for (int k = 0; k < 13781; k++) {
        float out[GB_BLOCK];
        gb_render(out, GB_BLOCK);
        for (int i = 0; i < GB_BLOCK; i++) assert(out[i] - out[i] == 0.f && std::fabs(out[i]) <= 1.f);
    }
}
static void a_send_moves_without_steps() {
    float step[2];
    for (int pass = 0; pass < 2; pass++) {
        gb_init();
        with_effects(0.5f);
        gb_part_note_on(0, 45, 100);
        slices(run_, 0, 300);
        if (pass) part_sends(0, 0, 127, 127);
        slices(run_, 300, 600);
        step[pass] = 0.f;
        for (int i = 300 * GB_BLOCK; i < 900 * GB_BLOCK; i++) {
            const float d = std::fabs(run_[i] - run_[i - 1]);
            step[pass] = d > step[pass] ? d : step[pass];
        }
    }
    assert(step[1] <= step[0] + 0.05f);
}
// with no send left and the tails gone, the effects stop; turning a send up again brings nothing old back
static void a_send_turned_down_and_up_brings_nothing_old() {
    gb_init();
    with_effects(0.1f);
    part_sends(0, 127, 0, 0);
    gb_part_note_on(0, 57, 100);
    slices(run_, 0, 100);
    gb_part_note_off(0, 57);
    part_sends(0, 0, 0, 0);
    for (int k = 0; k < 20; k++) slices(run_, 0, 1000);
    assert(!gb_fx_ringing());
    part_sends(0, 127, 0, 0);
    uint8_t v[FX_COUNT];
    memcpy(v, FX_DEFAULT, FX_COUNT);
    gb_fx_set(v);
    gb_fx_delay_seconds(2.f);
    slices(run_, 0, 1378);
    for (int i = 0; i < 44096; i++) assert(run_[i] == 0.f);
}

// ---- the effects a slice behind ----
static int onset(const float *x, int from, int n) {
    for (int i = from; i < n; i++) if (std::fabs(x[i]) > 2e-3f) return i;
    return -1;
}
static void effects_come_a_slice_late() {
    static float dry[11040], sent[11040], diff[11040];
    for (int pass = 0; pass < 2; pass++) {
        float *to = pass ? sent : dry;
        gb_init();
        with_effects(0.05f);
        uint8_t v[FX_COUNT];
        memcpy(v, FX_DEFAULT, FX_COUNT);
        v[FX_FEEDBACK] = 100;
        gb_fx_set(v);
        part_sends(0, pass ? 127 : 0, 0, 0);
        slices(to, 0, 100);                                          // the send arrives at its value
        gb_part_note_on(0, 57, 127);
        slices(to, 0, 4);
        gb_part_note_off(0, 57);
        slices(to, 4, 341);
    }
    for (int i = 0; i < 11040; i++) diff[i] = sent[i] - dry[i];
    const int start = onset(dry, 0, 11040), first = onset(diff, 0, 11040), second = onset(diff, first + 1800, 11040);
    assert(start >= 0 && std::abs(first - start - (2205 + GB_BLOCK)) <= 3);
    assert(std::abs(second - first - 2205) <= 4);                    // the spacing is the delay time
}
static void a_missing_wet_or_share_stays_bounded() {
    load_up();
    with_effects(0.03f);
    for (int p = 0; p < GB_PARTS; p++) part_sends(p, 127, 127, 127);
    for (int n : {60, 64, 67, 71}) gb_part_note_on(2, n, 100);
    for (int k = 0; k < 400; k++) {
        float out[GB_BLOCK], wet[GB_BLOCK];
        gb_render_lfo();
        if (k % 3) gb_render_effects(wet, GB_BLOCK);
        gb_render_voices(out, GB_BLOCK, 0);
        gb_render_finish(out, nullptr, k % 3 ? wet : nullptr, GB_BLOCK);
        for (int i = 0; i < GB_BLOCK; i++) assert(out[i] - out[i] == 0.f && std::fabs(out[i]) <= 1.f);
    }
}
static void silencing_drops_what_was_still_to_be_processed() {
    gb_init();
    with_effects(0.05f);
    part_sends(0, 127, 127, 127);
    gb_part_note_on(0, 57, 127);
    slices(run_, 0, 100);
    gb_kill(0);
    gb_effects_silence();
    slices(run_, 0, 200);
    for (int i = 64; i < 200 * GB_BLOCK; i++) assert(std::fabs(run_[i]) < 1e-6f);
    for (int i = 0; i < 64; i++) assert(std::fabs(run_[i]) < 0.05f);   // only what the killed voice leaves
}
static int dealt(int share) {
    int n = 0;
    for (int v = 0; v < GB_VOICES; v++) n += gb_test_share(v) == share;
    return n;
}
static void dealing_leaves_room_for_the_effects() {
    gb_init();
    with_effects(0.1f);
    for (int n : {60, 64, 67, 71}) gb_part_note_on(2, n, 100);
    gb_part_note_on(0, 40, 100); gb_part_note_on(1, 47, 100);
    gb_render_lfo();
    assert(dealt(0) == 3 && dealt(1) == 3);                          // nothing sent: even
    part_sends(0, 127, 0, 0);
    gb_render_lfo();
    assert(dealt(0) == 4 && dealt(1) == 2);                          // the usual weight, 1
    gb_fx_weight(3);
    gb_render_lfo();
    assert(dealt(0) >= 4 && dealt(0) <= 5 && dealt(0) + dealt(1) == 6);
    gb_fx_weight(0);
    gb_render_lfo();
    assert(dealt(0) == 3 && dealt(1) == 3);
    gb_fx_weight(99);                                                // held to 8
    gb_render_lfo();
    assert(dealt(0) == 6);
    gb_init();                                                       // back to the usual weight
}

// all sound off: the part's voices stop at once, so nothing feeds the effects again
static void killing_a_part_stops_it_at_once() {
    gb_init();
    with_effects(0.05f);
    gb_patch_t p;
    gb_default_patch(&p);
    p.release = 127; p.send_delay = p.send_reverb = 127;
    gb_part_patch(2, &p);
    for (int n : {60, 64, 67}) gb_part_note_on(2, n, 127);
    gb_part_sustain(2, 1);
    gb_part_note_on(0, 40, 127);
    slices(run_, 0, 100);
    gb_part_kill(2);
    gb_part_kill(0);
    gb_effects_silence();
    assert(gb_active() == 0);
    slices(run_, 0, 300);
    for (int i = 64; i < 300 * GB_BLOCK; i++) assert(std::fabs(run_[i]) < 1e-6f);
    gb_part_note_off(2, 60);                                       // late note-offs and the pedal do no harm
    gb_part_sustain(2, 0);
    gb_part_note_on(2, 62, 100);
    slices(run_, 0, 20);
    assert(gb_active() == 1);
    gb_part_kill(-1); gb_part_kill(99);
}
// overload with nothing else left to drop: the quietest voice goes, a releasing one first, and without a click
static void shedding_drops_the_quietest_voice() {
    gb_init();
    gb_patch_t p;
    gb_default_patch(&p);
    p.release = 100;
    gb_part_patch(2, &p);
    for (int n : {60, 64, 67, 71}) gb_part_note_on(2, n, 100);
    slices(run_, 0, 200);
    gb_part_note_off(2, 64);
    slices(run_, 200, 50);
    float before = 0.f;
    for (int i = 200 * GB_BLOCK + 1; i < 250 * GB_BLOCK; i++) before = std::fabs(run_[i] - run_[i - 1]) > before ? std::fabs(run_[i] - run_[i - 1]) : before;
    assert(gb_shed_voice() == 1);
    slices(run_, 250, 20);
    for (int i = 250 * GB_BLOCK; i < 270 * GB_BLOCK; i++) assert(std::fabs(run_[i] - run_[i - 1]) <= before + 0.02f);
    assert(gb_active() == 3);
    int still = 0;
    for (int v = 2; v < 6; v++) still |= gb_voice_note(v) == 64;
    assert(!still);                                                // the released one went
    assert(gb_shed_voice() && gb_shed_voice() && gb_shed_voice() && !gb_shed_voice());
}
static void the_sine_table_is_close() {
    gb_init();
    for (int i = 0; i <= 1024; i++)
        assert(std::fabs(gb_sine_table[i] - static_cast<float>(std::sin(6.283185307179586 * i / 1024.0))) < 3e-7f);
}
int main() {
    killing_a_part_stops_it_at_once();
    shedding_drops_the_quietest_voice();
    the_sine_table_is_close();
    effects_come_a_slice_late();
    a_missing_wet_or_share_stays_bounded();
    silencing_drops_what_was_still_to_be_processed();
    dealing_leaves_room_for_the_effects();
    dry_is_identical();
    part_send_echoes_only_that_part();
    sends_on_split_render_matches_whole();
    everything_up_stays_within_the_limit();
    a_send_moves_without_steps();
    a_send_turned_down_and_up_brings_nothing_old();
    split_render_matches_whole();
    split_with_steals_and_endings_matches_whole();
    sounding_voices_are_dealt_evenly();
    a_missing_share_stays_bounded();
    six_shapes_sound_and_differ();
    shape_is_ignored_on_parts_5_and_6();
    changing_shape_while_sounding_stays_bounded();
    table_sine_matches_within_1e4();
    bytebeat_pitch_stops_at_4000();
    wavebank_matches_balsas();
    five_parts_have_their_voices();
    wavetable_part_follows_pitch_and_position();
    bytebeat_part_sounds_and_follows_formula();
    new_parts_are_mono_legato();
    new_parts_extremes_stay_bounded_and_end();
    all_parts_keep_their_voices();
    level_scales_loudness();
    wheel_follows_the_bend_range();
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
    depth_zero_renders_as_before();
    lfo_waves_stay_in_range_and_run_at_speed();
    lfo_pitch_moves_frequency();
    lfo_volume_reaches_silence();
    lfo_cutoff_and_timbre_change_the_sound();
    octave_and_tune_transpose();
    glide_slows_legato();
    poly_part_in_mono_plays_one_voice();
    switching_voice_mode_releases_held_notes();
    extremes_with_lfo_stay_bounded();
    std::puts("engine: ok");
    return 0;
}
