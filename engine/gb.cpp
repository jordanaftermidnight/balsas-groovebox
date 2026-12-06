// SPDX-License-Identifier: GPL-3.0-or-later
// Voices: a Balsas shape (by part) -> our filter -> our envelopes.
#include <stdint.h>
#include <cmath>

#include "gb.h"
#include "parts.h"
#include "drums.h"
#include "fx.h"
#include "env.h"
#include "lfo.h"
#include "sine.h"
#include <math.h>
#include "svf.h"
#include "vf/shapes.h"

#if __STDC_HOSTED__
#include <new>
#else
inline void *operator new(__SIZE_TYPE__, void *p) noexcept { return p; }
#endif

extern "C" float gb_sine_table[1025] = {0.f};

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
    float gain;                              // from the velocity
    int midi;                                // the note asked for
    int part;
    int share;                               // which core renders it this slice (gb_render_lfo)
    int next_note, next_velocity;            // waiting for the fade of a taken voice (next_note < 0: none)
    bool next_off;                           // released while it was still waiting
    bool fresh, off_pending;                 // not rendered yet: a release waits for one block, or nothing is heard
};

// a part's patch and the envelope coefficients worked out from it, once
struct Part {
    gb_patch_t patch;
    gb::Adsr amp, fenv;
    float bend;
    float wheel;                             // -1..1 of the patch's range
    gb::Lfo lfo;
    float lfoHz, glideCoef;
    float lfoNow;                            // this block's LFO value
    float volume;                            // from the patch's level
    float sendFrom[3], sendNow[3];           // delay, reverb, chorus: this slice from, to
};

alignas(vf::Shapes) unsigned char store[GB_VOICES][sizeof(vf::Shapes)];
// Balsas's wavetables, made at build time (tools/make_wavebank.cpp): read where they lie, in the code space
const uint32_t wavebank[] = {
#include "wavebank.inc"
};
static_assert(sizeof wavebank == sizeof(vf::TableBank), "the bank made on the Mac is the engine's");
// parts 0..2 play the Balsas shape their sound asks for; part 3 is the wavetable, part 4 Bytebeat
const vf::ShapeId picked[6] = {vf::ShapeId::Analog, vf::ShapeId::PM2, vf::ShapeId::Fold,
                               vf::ShapeId::PdWarp, vf::ShapeId::PdReso, vf::ShapeId::Formant};
constexpr float kByteTopHz = 4000.f;         // above this Bytebeat costs far more and is noise either way
Voice voices[GB_VOICES];
Part parts[GB_PARTS];
float smoothCoef;

// The shared effects' three buses (delay, reverb, chorus), one set for each core that renders voices
float bus[2][3][GB_BLOCK] __attribute__((aligned(32)));
bool sending;                                // decided once a slice: anything to send, or still ringing
// The slice's summed sends, kept for the next one: written when a slice is finished, read by the effects after that
float held[3][GB_BLOCK] __attribute__((aligned(32)));
int fxWeight;                                // how many voices' work the effects are, for dealing
void forgetHeld() {
    for (int b = 0; b < 3; b++)
        for (int i = 0; i < GB_BLOCK; i++) held[b][i] = 0.f;
}
float drumReverb, drumChorus, drumReverbNow, drumChorusNow;
inline float sendGain(int v) { const float u = static_cast<float>(v) * (1.f / 127.f); return u * u; }
// towards the target, arriving: a send at 0 is exactly 0
inline float approach(float now, float to, float k) {
    now += (to - now) * k;
    return now - to < 1e-4f && to - now < 1e-4f ? to : now;
}

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float unit(int v) { return static_cast<float>(v) * (1.f / 127.f); }
// 0..127 -> 1 ms .. 4 s, equal ratios per step
inline float seconds(int v) { return 0.001f * std::exp(static_cast<float>(v) * (8.29404964f / 127.f)); }
inline bool finite(float x) { return x - x == 0.f; }
// voices 0, 1: parts 0, 1; 2..5: part 2; 6, 7: parts 3, 4; the spare ones (8..11) sound like part 2
inline int partOf(int v) { return v < 2 ? v : v == 6 ? 3 : v == 7 ? 4 : 2; }
inline bool valid(int v) { return v >= 0 && v < GB_VOICES; }
inline float velocityGain(int vel) {
    const float u = unit(clampi(vel, 1, 127));
    return 0.25f + 0.75f * u * u;
}

// linear to 0.8, then a soft knee that never reaches 1
inline float softClip(float x) {
    const float a = std::fabs(x);
    if (a <= 0.8f) return x;
    const float e = a - 0.8f, y = 0.8f + 0.2f * (e / (e + 0.2f));
    return x < 0.f ? -y : y;
}

// the envelope's settings from the part, its present value and stage kept
void takeTimes(gb::Adsr &e, const gb::Adsr &from) {
    e.attackStep = from.attackStep;
    e.decayCoef = from.decayCoef;
    e.releaseCoef = from.releaseCoef;
    e.sustain = from.sustain;
}
void applyTimes(Voice &v) {
    takeTimes(v.amp, parts[v.part].amp);
    takeTimes(v.fenv, parts[v.part].fenv);
}

void start(Voice &v, int note, int velocity) {
    const gb_patch_t &p = parts[v.part].patch;
    v.midi = clampi(note, 0, 127);
    v.target = static_cast<float>(v.midi);
    v.gain = velocityGain(velocity);
    if (!v.amp.active() && v.level == 0.f) {  // from silence: no glide, nothing left in the filter
        v.note = v.target;
        v.timbre = unit(p.timbre);
        v.color = unit(p.color);
        v.filter.reset();
        v.fenv.value = 0.f;
    }
    v.fresh = true;
    v.off_pending = false;
    v.amp.gate(true);
    v.fenv.gate(true);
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
    p->lfo_wave = 0;
    p->lfo_speed = 64;
    p->lfo_depth = 0;
    p->lfo_target = 1;
    p->octave = 3;
    p->tune = 12;
    p->glide = 0;
    p->bend = 2;
    p->mono = 0;
    p->level = 64;
    p->shape = 0;
    p->send_delay = p->send_reverb = p->send_chorus = 0;
}

extern "C" void gb_part_patch(int part, const gb_patch_t *p) {
    if (part < 0 || part >= GB_PARTS) return;
    Part &q = parts[part];
    gb_patch_t &d = q.patch;
    d.timbre = clampi(p->timbre, 0, 127);
    d.color = clampi(p->color, 0, 127);
    d.cutoff = clampi(p->cutoff, 0, 127);
    d.resonance = clampi(p->resonance, 0, 127);
    d.mode = clampi(p->mode, 0, 2);
    d.attack = clampi(p->attack, 0, 127);
    d.decay = clampi(p->decay, 0, 127);
    d.sustain = clampi(p->sustain, 0, 127);
    d.release = clampi(p->release, 0, 127);
    d.fenv_amount = clampi(p->fenv_amount, 0, 127);
    d.fenv_decay = clampi(p->fenv_decay, 0, 127);
    d.lfo_wave = clampi(p->lfo_wave, 0, 3);
    d.lfo_speed = clampi(p->lfo_speed, 0, 127);
    d.lfo_depth = clampi(p->lfo_depth, 0, 127);
    d.lfo_target = clampi(p->lfo_target, 0, 3);
    d.octave = clampi(p->octave, 0, 6);
    d.tune = clampi(p->tune, 0, 24);
    d.glide = clampi(p->glide, 0, 127);
    d.bend = clampi(p->bend, 1, 24);
    d.mono = clampi(p->mono, 0, 1);
    d.level = clampi(p->level, 0, 127);
    d.shape = clampi(p->shape, 0, 5);
    d.send_delay = clampi(p->send_delay, 0, 127);
    d.send_reverb = clampi(p->send_reverb, 0, 127);
    d.send_chorus = clampi(p->send_chorus, 0, 127);
    q.volume = static_cast<float>(d.level) * (1.f / 64.f);
    q.volume *= q.volume;
    // 0.05 .. 20 Hz and 15 ms .. 1.5 s, equal ratios per step
    q.lfoHz = 0.05f * std::exp(static_cast<float>(d.lfo_speed) * (5.99146455f / 127.f));
    const float tau = 0.015f * std::exp(static_cast<float>(d.glide) * (4.60517019f / 127.f));
    q.glideCoef = 1.f - std::exp(-(float)GB_BLOCK / (tau * kSr));
    gb_parts_mode(part, d.mono);
    q.amp.set(seconds(d.attack), seconds(d.decay), unit(d.sustain), seconds(d.release), kSteps);
    q.fenv.set(0.001f, seconds(d.fenv_decay), 0.f, seconds(d.release), kSteps);
    for (Voice &v : voices)
        if (v.part == part) applyTimes(v);
}

extern "C" void gb_set_patch(const gb_patch_t *p) {
    for (int i = 0; i < GB_PARTS; i++) gb_part_patch(i, p);
}

extern "C" void gb_init(void) {
    smoothCoef = 1.f - std::exp(-(float)GB_BLOCK / (0.010f * kSr));
    for (int i = 0; i <= 256; i++) {                 // a quarter by its series, the rest by symmetry (no libm)
        const float x = 1.57079632679f * static_cast<float>(i) / 256.f, q = x * x;
        const float s = x * (1.f - q / 6.f * (1.f - q / 20.f * (1.f - q / 42.f * (1.f - q / 72.f * (1.f - q / 110.f)))));
        gb_sine_table[i] = gb_sine_table[512 - i] = s;
        gb_sine_table[512 + i] = gb_sine_table[1024 - i] = -s;
    }
    gb_sine_table[512] = 0.f;
    for (int i = 0; i < GB_VOICES; i++) {
        Voice &v = voices[i];
        v.shapes = new (store[i]) vf::Shapes;
        v.shapes->init(kSr, reinterpret_cast<const vf::TableBank *>(wavebank));
        v.filter.reset();
        v.amp = gb::Adsr();
        v.fenv = gb::Adsr();
        v.note = v.target = 69.f;
        v.timbre = v.color = v.level = 0.f;
        v.gain = 1.f;
        v.midi = 69;
        v.part = partOf(i);
        v.share = -1;
        v.next_note = -1;
        v.next_off = false;
        v.fresh = v.off_pending = false;
    }
    for (Part &q : parts) q = Part();
    sending = false;
    forgetHeld();
    fxWeight = 1;                            // measured on the unit: 1.94 ms in the busy jam, 3 gave 2.11
    drumReverb = drumChorus = drumReverbNow = drumChorusNow = 0.f;
    gb_fx_reset();
    gb_patch_t p;
    gb_default_patch(&p);
    gb_set_patch(&p);
    gb_parts_reset();
    gb_drums_reset();
}

extern "C" void gb_voice_on(int i, int note, int velocity) {
    if (!valid(i)) return;
    voices[i].next_note = -1;
    start(voices[i], note, velocity);
}

extern "C" void gb_voice_glide(int i, int note) {
    if (!valid(i)) return;
    Voice &v = voices[i];
    v.midi = clampi(note, 0, 127);
    v.target = static_cast<float>(v.midi);
}

extern "C" void gb_voice_steal(int i, int note, int velocity) {
    if (!valid(i)) return;
    Voice &v = voices[i];
    if (!v.amp.active() && v.level == 0.f) {
        gb_voice_on(i, note, velocity);
        return;
    }
    v.next_note = clampi(note, 0, 127);
    v.next_velocity = velocity;
    v.next_off = false;
}

extern "C" void gb_voice_off(int i) {
    if (!valid(i)) return;
    Voice &v = voices[i];
    if (v.next_note >= 0) {
        v.next_off = true;                   // it will start, then release
        return;
    }
    if (v.fresh && v.amp.active()) {
        v.off_pending = true;
        return;
    }
    v.amp.gate(false);
    v.fenv.gate(false);
}

extern "C" void gb_kill(int i) {
    if (!valid(i)) return;
    Voice &v = voices[i];
    v.amp = gb::Adsr();
    v.fenv = gb::Adsr();
    v.level = 0.f;
    v.next_note = -1;
    v.fresh = v.off_pending = false;
    applyTimes(v);
}

extern "C" void gb_wheel(int part, float position) {
    if (part >= 0 && part < GB_PARTS && finite(position)) parts[part].wheel = position < -1.f ? -1.f : position > 1.f ? 1.f : position;
}

extern "C" void gb_bend(int part, float semitones) {
    if (part >= 0 && part < GB_PARTS && finite(semitones)) parts[part].bend = semitones;
}

extern "C" void gb_drum_fx(int reverb, int chorus) {
    drumReverb = sendGain(clampi(reverb, 0, 127));
    drumChorus = sendGain(clampi(chorus, 0, 127));
}

extern "C" int gb_shed_voice(void) {
    Voice *best = nullptr;
    bool bestReleasing = false;
    for (Voice &v : voices) {
        if (!v.amp.active() && v.next_note < 0) continue;
        const bool releasing = v.amp.stage == gb::Adsr::RELEASE;
        if (!best || (releasing && !bestReleasing) || (releasing == bestReleasing && v.level < best->level)) {
            best = &v;
            bestReleasing = releasing;
        }
    }
    if (!best) return 0;
    best->next_note = -1;                    // its level is left: the next block ramps it to silence
    best->off_pending = false;
    best->amp.value = 0.f;
    best->amp.stage = gb::Adsr::IDLE;
    best->fenv.value = 0.f;
    best->fenv.stage = gb::Adsr::IDLE;
    return 1;
}

static bool sounding(const Voice &v) { return v.next_note >= 0 || v.amp.active() || v.level != 0.f; }

extern "C" void gb_render_lfo(void) {
    for (Part &q : parts) q.lfoNow = q.lfo.step(q.patch.lfo_wave, q.lfoHz, kSteps);
    bool any = gb_drums_sending() || drumReverb > 0.f || drumChorus > 0.f || drumReverbNow > 0.f || drumChorusNow > 0.f;
    for (Part &q : parts) {
        const int want[3] = {q.patch.send_delay, q.patch.send_reverb, q.patch.send_chorus};
        for (int b = 0; b < 3; b++) {
            q.sendFrom[b] = q.sendNow[b];
            q.sendNow[b] = approach(q.sendNow[b], sendGain(want[b]), smoothCoef);
            any = any || q.sendFrom[b] > 0.f || q.sendNow[b] > 0.f;
        }
    }
    any = any || gb_fx_ringing();
    if (sending && !any) gb_effects_silence();   // stopping: nothing old may come back later
    sending = any;
    // decided here, once, so that each voice is rendered by one core only. Share 1 starts with the effects' weight.
    int load[2] = {0, sending ? fxWeight : 0};
    for (Voice &v : voices) {
        v.share = sounding(v) ? (load[1] < load[0] ? 1 : 0) : -1;
        if (v.share >= 0) load[v.share]++;
    }
}

extern "C" void gb_fx_weight(int voices_) { fxWeight = clampi(voices_, 0, 8); }

extern "C" int gb_fx_weight_now(void) { return fxWeight; }

extern "C" void gb_effects_silence(void) {
    gb_fx_silence();
    forgetHeld();
}

extern "C" void gb_render_effects(float *wet, int n) {
    if (n > GB_BLOCK) n = GB_BLOCK;
    if (n <= 0) return;
    for (int i = 0; i < n; i++) wet[i] = 0.f;
    if (sending) gb_fx_process(held[0], held[1], held[2], wet, n);
}

extern "C" void gb_render_voices(float *out, int n, int share) {
    if (n > GB_BLOCK) n = GB_BLOCK;
    for (int i = 0; i < n; i++) out[i] = 0.f;
    if (n <= 0) return;
    float (*const to)[GB_BLOCK] = bus[share == 1 ? 1 : 0];
    if (sending)
        for (int b = 0; b < 3; b++)
            for (int i = 0; i < GB_BLOCK; i++) to[b][i] = 0.f;
    for (Voice &v : voices) {
        const bool fading = v.next_note >= 0;
        if (share >= 0 ? v.share != share : !sounding(v)) continue;
        const Part &q = parts[v.part];
        const gb_patch_t &patch = q.patch;
        v.note += (v.target - v.note) * q.glideCoef;
        v.timbre += (unit(patch.timbre) - v.timbre) * smoothCoef;
        v.color += (unit(patch.color) - v.color) * smoothCoef;
        // the LFO: how far, and to what (depth 0 changes nothing at all)
        const float depth = unit(patch.lfo_depth), swing = q.lfoNow * depth;
        const int target = patch.lfo_target;
        const float tremolo = target == 3 ? 1.f - depth * (1.f - q.lfoNow) * 0.5f : 1.f;
        const float amp = fading ? 0.f : v.amp.step() * v.gain * tremolo * q.volume;
        const float fe = v.fenv.step();
        const int moved = static_cast<int>(fe * static_cast<float>(patch.fenv_amount))
                          + (target == 1 ? static_cast<int>(swing * 64.f) : 0);
        const int open = clampi(patch.cutoff + moved, 0, 127);
        v.filter.set(gb::cutoffHz(open), unit(patch.resonance), kSr);

        float osc[GB_BLOCK];
        float semis = v.note + q.bend + q.wheel * static_cast<float>(patch.bend) - 69.f + static_cast<float>(12 * (patch.octave - 3) + (patch.tune - 12));
        if (target == 0) semis += q.lfoNow * depth * depth * 12.f;
        float timbre = v.timbre;
        if (target == 2) {
            timbre += swing * 0.5f;
            timbre = timbre < 0.f ? 0.f : timbre > 1.f ? 1.f : timbre;
        }
        const vf::ShapeId id = v.part == 3 ? vf::ShapeId::Wavetable : v.part == 4 ? vf::ShapeId::Bytebeat : picked[patch.shape];
        float hz = 440.f * std::exp2(semis * (1.f / 12.f));
        if (id == vf::ShapeId::Bytebeat && hz > kByteTopHz) hz = kByteTopHz;
        vf::RenderIn in{hz, timbre, v.color, nullptr, nullptr, false};
        v.shapes->render(id, in, osc, n);

        const gb::FilterMode mode = static_cast<gb::FilterMode>(patch.mode);
        float g = v.level;
        float dry[GB_BLOCK];
        const float step = (amp - v.level) / static_cast<float>(n);
        gb::Svf filter = v.filter;           // a copy the compiler can keep in registers: out cannot alias it
        for (int i = 0; i < n; i++) {
            float y = filter.tick(osc[i], mode);
            if (!finite(y)) {                // never let a NaN or infinity out, and do not keep it
                filter.reset();
                y = 0.f;
            }
            g += step;
            dry[i] = y * g * kVoiceGain;
            out[i] += dry[i];
        }
        v.filter = filter;
        for (int b = 0; b < 3 && sending; b++) {
            if (q.sendFrom[b] == 0.f && q.sendNow[b] == 0.f) continue;
            float s = q.sendFrom[b];
            const float ds = (q.sendNow[b] - s) / static_cast<float>(n);
            for (int i = 0; i < n; i++) {
                s += ds;
                to[b][i] += dry[i] * s;
            }
        }
        v.level = amp;
        if (!fading) {
            v.fresh = false;
            if (v.off_pending) {
                v.off_pending = false;
                v.amp.gate(false);
                v.fenv.gate(false);
            }
        }

        if (fading) {                        // faded out: now the new note, from silence
            const int note = v.next_note;
            v.next_note = -1;
            v.level = 0.f;
            v.amp.value = 0.f;
            v.amp.stage = gb::Adsr::IDLE;
            start(v, note, v.next_velocity);
            v.off_pending = v.next_off;
        }
    }
}

extern "C" void gb_render_finish(float *out, const float *other, const float *wet, int n) {
    if (n > GB_BLOCK) n = GB_BLOCK;
    if (n <= 0) return;
    if (other)
        for (int i = 0; i < n; i++) out[i] += other[i];
    if (!sending) {
        gb_drums_render(out, nullptr, n);
    } else {
        float drums[GB_BLOCK];
        for (int i = 0; i < n; i++) drums[i] = 0.f;
        if (other)                           // the second core's half of the buses
            for (int b = 0; b < 3; b++)
                for (int i = 0; i < n; i++) bus[0][b][i] += bus[1][b][i];
        gb_drums_render(drums, bus[0][0], n);
        const float reverb = drumReverbNow, chorus = drumChorusNow;
        drumReverbNow = approach(reverb, drumReverb, smoothCoef);
        drumChorusNow = approach(chorus, drumChorus, smoothCoef);
        const float dr = (drumReverbNow - reverb) / static_cast<float>(n), dc = (drumChorusNow - chorus) / static_cast<float>(n);
        for (int i = 0; i < n; i++) {
            out[i] += drums[i];
            bus[0][1][i] += drums[i] * (reverb + dr * static_cast<float>(i + 1));
            bus[0][2][i] += drums[i] * (chorus + dc * static_cast<float>(i + 1));
        }
        for (int b = 0; b < 3; b++)
            for (int i = 0; i < GB_BLOCK; i++) held[b][i] = i < n ? bus[0][b][i] : 0.f;
        if (wet)
            for (int i = 0; i < n; i++) out[i] += wet[i];
    }
    for (int i = 0; i < n; i++) out[i] = softClip(out[i]);
}

extern "C" void gb_render(float *out, int n) {
    float wet[GB_BLOCK];
    gb_render_lfo();
    gb_render_effects(wet, n);
    gb_render_voices(out, n, -1);
    gb_render_finish(out, nullptr, wet, n);
}

extern "C" int gb_voice_active(int i) { return valid(i) && (voices[i].amp.active() || voices[i].next_note >= 0); }

extern "C" int gb_voice_note(int i) {
    if (!gb_voice_active(i)) return -1;
    return voices[i].next_note >= 0 ? voices[i].next_note : voices[i].midi;
}

extern "C" int gb_active(void) {
    int n = 0;
    for (int i = 0; i < GB_VOICES; i++) n += gb_voice_active(i);
    return n + gb_drum_active();
}

#ifdef GB_TEST
extern "C" int gb_test_share(int i) { return valid(i) ? voices[i].share : -1; }
extern "C" float gb_test_pitch(int i) { return valid(i) ? voices[i].note : 0.f; }
extern "C" void gb_test_poison(int i) {
    if (valid(i)) voices[i].filter.ic1 = voices[i].filter.ic2 = __builtin_nanf("");
}
#endif
