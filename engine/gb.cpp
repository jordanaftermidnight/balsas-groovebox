// SPDX-License-Identifier: GPL-3.0-or-later
// Voices: Balsas Analog -> our filter -> our envelopes.
#include <stdint.h>
#include <cmath>

#include "gb.h"
#include "env.h"
#include "svf.h"
#include "vf/shapes.h"

#if __STDC_HOSTED__
#include <new>
#else
inline void *operator new(__SIZE_TYPE__, void *p) noexcept { return p; }
#endif

namespace {

constexpr float kSr = 44100.f;
constexpr float kSteps = kSr / GB_BLOCK;     // control steps a second
constexpr float kVoiceGain = 0.25f;

struct Voice {
    vf::Shapes *shapes;
    gb::Svf filter;
    gb::Adsr amp, fenv;
    float note, target;                      // semitones; the pitch glides to target
    float timbre, color;
    float level;                             // amplitude at the end of the last block
};

alignas(vf::Shapes) unsigned char store[GB_VOICES][sizeof(vf::Shapes)];
Voice voices[GB_VOICES];
gb_patch_t patch;
float glideCoef, smoothCoef;

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float unit(int v) { return static_cast<float>(v) * (1.f / 127.f); }
// 0..127 -> 1 ms .. 4 s, equal ratios per step
inline float seconds(int v) { return 0.001f * std::exp(static_cast<float>(v) * (8.29404964f / 127.f)); }
inline bool finite(float x) { return x - x == 0.f; }

// linear to 0.8, then a soft knee that never reaches 1
inline float softClip(float x) {
    const float a = std::fabs(x);
    if (a <= 0.8f) return x;
    const float e = a - 0.8f, y = 0.8f + 0.2f * (e / (e + 0.2f));
    return x < 0.f ? -y : y;
}

void applyTimes(Voice &v) {
    v.amp.set(seconds(patch.attack), seconds(patch.decay), unit(patch.sustain), seconds(patch.release), kSteps);
    v.fenv.set(0.001f, seconds(patch.fenv_decay), 0.f, seconds(patch.release), kSteps);
}

}  // namespace

extern "C" void gb_default_patch(gb_patch_t *p) {
    p->timbre = 0;
    p->color = 64;
    p->cutoff = 90;
    p->resonance = 30;
    p->mode = gb::LOWPASS;
    p->attack = 2;
    p->decay = 60;
    p->sustain = 100;
    p->release = 40;
    p->fenv_amount = 40;
    p->fenv_decay = 60;
}

extern "C" void gb_set_patch(const gb_patch_t *p) {
    patch.timbre = clampi(p->timbre, 0, 127);
    patch.color = clampi(p->color, 0, 127);
    patch.cutoff = clampi(p->cutoff, 0, 127);
    patch.resonance = clampi(p->resonance, 0, 127);
    patch.mode = clampi(p->mode, 0, 2);
    patch.attack = clampi(p->attack, 0, 127);
    patch.decay = clampi(p->decay, 0, 127);
    patch.sustain = clampi(p->sustain, 0, 127);
    patch.release = clampi(p->release, 0, 127);
    patch.fenv_amount = clampi(p->fenv_amount, 0, 127);
    patch.fenv_decay = clampi(p->fenv_decay, 0, 127);
    for (Voice &v : voices) applyTimes(v);
}

extern "C" void gb_init(void) {
    glideCoef = 1.f - std::exp(-(float)GB_BLOCK / (0.015f * kSr));
    smoothCoef = 1.f - std::exp(-(float)GB_BLOCK / (0.010f * kSr));
    for (int i = 0; i < GB_VOICES; i++) {
        Voice &v = voices[i];
        v.shapes = new (store[i]) vf::Shapes;
        v.shapes->init(kSr, nullptr);
        v.filter.reset();
        v.amp = gb::Adsr();
        v.fenv = gb::Adsr();
        v.note = v.target = 69.f;
        v.timbre = v.color = v.level = 0.f;
    }
    gb_patch_t p;
    gb_default_patch(&p);
    gb_set_patch(&p);
}

extern "C" void gb_note_on(int i, int midi_note) {
    if (i < 0 || i >= GB_VOICES) return;
    Voice &v = voices[i];
    v.target = static_cast<float>(clampi(midi_note, 0, 127));
    if (!v.amp.active()) {                   // from silence: no glide, nothing left in the filter
        v.note = v.target;
        v.timbre = unit(patch.timbre);
        v.color = unit(patch.color);
        v.filter.reset();
        v.level = 0.f;
        v.fenv.value = 0.f;
    }
    v.amp.gate(true);
    v.fenv.gate(true);
}

extern "C" void gb_note_off(int i) {
    if (i < 0 || i >= GB_VOICES) return;
    voices[i].amp.gate(false);
    voices[i].fenv.gate(false);
}

extern "C" void gb_kill(int i) {
    if (i < 0 || i >= GB_VOICES) return;
    voices[i].amp = gb::Adsr();
    voices[i].fenv = gb::Adsr();
    voices[i].level = 0.f;
    applyTimes(voices[i]);
}

extern "C" void gb_render(float *out, int n) {
    if (n > GB_BLOCK) n = GB_BLOCK;
    for (int i = 0; i < n; i++) out[i] = 0.f;
    if (n <= 0) return;
    const gb::FilterMode mode = static_cast<gb::FilterMode>(patch.mode);
    for (Voice &v : voices) {
        if (!v.amp.active() && v.level == 0.f) continue;
        v.note += (v.target - v.note) * glideCoef;
        v.timbre += (unit(patch.timbre) - v.timbre) * smoothCoef;
        v.color += (unit(patch.color) - v.color) * smoothCoef;
        const float amp = v.amp.step();
        const float fe = v.fenv.step();
        const int open = clampi(patch.cutoff + static_cast<int>(fe * static_cast<float>(patch.fenv_amount)), 0, 127);
        v.filter.set(gb::cutoffHz(open), unit(patch.resonance), kSr);

        float osc[GB_BLOCK];
        vf::RenderIn in{440.f * std::exp2((v.note - 69.f) * (1.f / 12.f)), v.timbre, v.color, nullptr, nullptr, false};
        v.shapes->render(vf::ShapeId::Analog, in, osc, n);

        float g = v.level;
        const float step = (amp - v.level) / static_cast<float>(n);
        for (int i = 0; i < n; i++) {
            float y = v.filter.tick(osc[i], mode);
            if (!finite(y)) {                // never let a NaN or infinity out, and do not keep it
                v.filter.reset();
                y = 0.f;
            }
            g += step;
            out[i] += y * g * kVoiceGain;
        }
        v.level = amp;
    }
    for (int i = 0; i < n; i++) out[i] = softClip(out[i]);
}

extern "C" int gb_active(void) {
    int n = 0;
    for (const Voice &v : voices) n += v.amp.active();
    return n;
}

#ifdef GB_TEST
extern "C" void gb_test_poison(int i) {
    if (i >= 0 && i < GB_VOICES) voices[i].filter.ic1 = voices[i].filter.ic2 = __builtin_nanf("");
}
#endif
