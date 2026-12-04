// SPDX-License-Identifier: GPL-3.0-or-later
// One player a lane: ADPCM decoded as it goes, linear interpolation for tune, an exponential decay.
#include <stdint.h>
#include <cmath>

#include "adpcm.h"
#include "drums.h"
#include "kit.h"

namespace {

constexpr float kSr = 44100.f;
constexpr float kFull = 0.35f / 32768.f;         // a full-scale sample at level 100, velocity 127
constexpr float kDeclick = 0.9f;                 // what is left of a cut sound, per sample: gone in about 1 ms

struct Lane {
    const uint8_t *data;
    uint32_t samples, next;                      // next: the sample to decode
    adpcm_t dec;
    float s0, s1, frac;                          // the two samples around the play position
    float gain, env, envCoef;
    float rate;
    float last, tail;                            // the last output, and what is fading out of a cut one
    uint32_t order;
    uint8_t active, choke;
    int level, tune, decay;
};

const kit_head_t *kit_;
Lane lane_[KIT_LANES];
uint32_t clock_;

inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

float decode(Lane &l) {
    if (l.next >= l.samples) {
        l.next++;
        return 0.f;
    }
    const unsigned nibble = (l.data[l.next >> 1] >> (4u * (l.next & 1u))) & 15u;
    l.next++;
    return static_cast<float>(adpcm_step(&l.dec, nibble));
}

void cut(Lane &l) {
    if (!l.active) return;
    l.active = 0;
    l.tail += l.last;
    l.last = 0.f;
}

void apply(Lane &l) {
    l.rate = std::exp2(static_cast<float>(l.tune - 64) * (1.f / 64.f));     // +-1 octave over the range
    // decay 127: none. Else 5 ms .. 2 s to 1 %.
    l.envCoef = l.decay >= 127 ? 1.f
                               : std::exp(-4.6f / (0.005f * std::exp(static_cast<float>(l.decay) * (5.99146455f / 127.f)) * kSr));
}

}  // namespace

extern "C" void gb_drum_stop_all(void) {
    for (Lane &l : lane_) cut(l);
}

extern "C" void gb_drum_kit(const void *kit) {
    gb_drum_stop_all();
    kit_ = static_cast<const kit_head_t *>(kit);
}

extern "C" void gb_drums_reset(void) {
    kit_ = nullptr;
    clock_ = 0;
    for (Lane &l : lane_) {
        l = Lane();
        l.level = 100;
        l.tune = 64;
        l.decay = 127;
        apply(l);
    }
}

extern "C" void gb_drum_lane(int i, int level, int tune, int decay) {
    if (i < 0 || i >= KIT_LANES) return;
    Lane &l = lane_[i];
    l.level = clampi(level, 0, 127);
    l.tune = clampi(tune, 0, 127);
    l.decay = clampi(decay, 0, 127);
    apply(l);
}

extern "C" void gb_drum_hit(int i, int velocity) {
    if (i < 0 || i >= KIT_LANES || velocity <= 0 || !kit_) return;
    Lane &l = lane_[i];
    const kit_lane_t &k = kit_->lane[i];
    cut(l);
    if (!k.samples || !l.level) return;
    if (k.choke)
        for (int j = 0; j < KIT_LANES; j++)
            if (j != i && lane_[j].active && lane_[j].choke == k.choke) cut(lane_[j]);
    const float v = static_cast<float>(clampi(velocity, 1, 127)) * (1.f / 127.f);
    const float level = static_cast<float>(l.level) * (1.f / 100.f);
    l.data = reinterpret_cast<const uint8_t *>(kit_) + k.offset;
    l.samples = k.samples;
    l.next = 0;
    l.dec = adpcm_t{0, 0};
    l.s0 = decode(l);
    l.s1 = decode(l);
    l.frac = 0.f;
    l.gain = level * level * (0.25f + 0.75f * v * v) * kFull;
    l.env = 1.f;
    l.order = ++clock_;
    l.choke = k.choke;
    l.active = 1;
}

extern "C" void gb_drum_stop_oldest(void) {
    Lane *oldest = nullptr;
    for (Lane &l : lane_)
        if (l.active && (!oldest || l.order < oldest->order)) oldest = &l;
    if (oldest) cut(*oldest);
}

extern "C" int gb_drum_active(void) {
    int n = 0;
    for (const Lane &l : lane_) n += l.active;
    return n;
}

extern "C" void gb_drums_render(float *out, int n) {
    for (Lane &l : lane_) {
        if (!l.active && l.tail == 0.f) continue;
        for (int i = 0; i < n; i++) {
            float y = 0.f;
            if (l.active) {
                y = (l.s0 + (l.s1 - l.s0) * l.frac) * l.gain * l.env;
                l.env *= l.envCoef;
                l.frac += l.rate;
                while (l.frac >= 1.f) {
                    l.s0 = l.s1;
                    l.s1 = decode(l);
                    l.frac -= 1.f;
                }
                // past the end (both samples are zeros), or decayed away
                if (l.next >= l.samples + 2u || l.env < 0.001f) l.active = 0;
                l.last = l.active ? y : 0.f;
                if (!l.active) l.tail += y;
            }
            out[i] += y + l.tail;
            l.tail *= kDeclick;
        }
        if (std::fabs(l.tail) < 1e-5f) l.tail = 0.f;
    }
}
