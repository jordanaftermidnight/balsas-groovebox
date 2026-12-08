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
    int sweep, filter, drive, crunch;
    float semis, sweepEnv, sweepCoef;            // pitch sweep: semitones at the hit, decaying
    float a, lp;                                 // one-pole filter
    float driveGain, crunchStep, held;
    int hold, holdLeft;
    float sendNow, sendTo;                       // into the delay: smoothed
};

struct Source { const kit_head_t *kit; uint8_t lane; };
Source src_[KIT_LANES];                          // where each lane gets its sound: a kit and one of its lanes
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

void applyShape(Lane &l) {
    float s = static_cast<float>(l.sweep - 64) * (1.f / 63.f);
    if (s < -1.f) s = -1.f;
    const float mag = s < 0.f ? -s : s;
    l.semis = 24.f * s;
    l.sweepCoef = std::exp(-4.6f / ((0.02f + 0.25f * mag) * kSr));
    if (l.filter == 64) {
        l.a = 0.f;
    } else {
        const float hz = l.filter < 64 ? 200.f * std::exp(static_cast<float>(l.filter) * (4.4998097f / 63.f))   // 200..18k
                                       : 20.f * std::exp(static_cast<float>(l.filter - 65) * (5.2983174f / 62.f));  // 20..4k
        l.a = 1.f - std::exp(-6.2831853f * hz / kSr);
    }
    const float d = static_cast<float>(l.drive) * (1.f / 127.f);
    l.driveGain = 1.f + 7.f * d * d;
    l.hold = 1 + (15 * l.crunch) / 127;                          // sample rate down to 1/16
    l.crunchStep = static_cast<float>(1 << ((11 * l.crunch) / 127));   // 16 bits down to 5
}

// crunch, then drive, then the filter, on a sample in the 16-bit range
inline float shape(Lane &l, float x) {
    if (l.crunch) {
        if (l.holdLeft <= 0) {
            const float q = x / l.crunchStep;
            int n = static_cast<int>(q);
            if (static_cast<float>(n) > q) n--;                  // floor, without the library call
            l.held = static_cast<float>(n) * l.crunchStep;
            l.holdLeft = l.hold;
        }
        l.holdLeft--;
        x = l.held;
    }
    if (l.drive) {                                               // soft clip; a full-scale sample stays full scale
        const float v = x * (l.driveGain / 32768.f);
        x = v / (1.f + (v < 0.f ? -v : v)) * ((1.f + l.driveGain) / l.driveGain) * 32768.f;
    }
    if (l.a > 0.f) {
        l.lp += l.a * (x - l.lp);
        x = l.filter < 64 ? l.lp : x - l.lp;
    }
    return x;
}

void apply(Lane &l) {
    l.rate = std::exp2(static_cast<float>(l.tune - 64) * (1.f / 64.f));     // +-1 octave over the range
    // decay 127: none. Else 50 ms .. 3 s to 1 %, equal ratios per step: the lowest is still a short sound.
    l.envCoef = l.decay >= 127 ? 1.f
                               : std::exp(-4.6f / (0.05f * std::exp(static_cast<float>(l.decay) * (4.09434456f / 127.f)) * kSr));   // ln 60
}

}  // namespace

extern "C" void gb_drum_stop_all(void) {
    for (Lane &l : lane_) cut(l);
}

extern "C" void gb_drum_kit(const void *kit) {
    gb_drum_stop_all();
    for (int i = 0; i < KIT_LANES; i++) src_[i] = Source{static_cast<const kit_head_t *>(kit), static_cast<uint8_t>(i)};
}

extern "C" void gb_drum_lane_source(int lane, const void *kit, int src_lane) {
    if (lane < 0 || lane >= KIT_LANES || src_lane < 0 || src_lane >= KIT_LANES) return;
    cut(lane_[lane]);
    src_[lane] = Source{static_cast<const kit_head_t *>(kit), static_cast<uint8_t>(src_lane)};
}

extern "C" void gb_drums_reset(void) {
    for (Source &s : src_) s = Source{nullptr, 0};
    clock_ = 0;
    for (Lane &l : lane_) {
        l = Lane();
        l.level = 100;
        l.tune = 64;
        l.decay = 127;
        l.sweep = l.filter = 64;
        apply(l);
        applyShape(l);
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

extern "C" void gb_drum_shape(int i, int sweep, int filter, int drive, int crunch) {
    if (i < 0 || i >= KIT_LANES) return;
    Lane &l = lane_[i];
    l.sweep = clampi(sweep, 0, 127);
    l.filter = clampi(filter, 0, 127);
    l.drive = clampi(drive, 0, 127);
    l.crunch = clampi(crunch, 0, 127);
    applyShape(l);
}

extern "C" void gb_drum_hit(int i, int velocity) {
    if (i < 0 || i >= KIT_LANES || velocity <= 0 || !src_[i].kit) return;
    Lane &l = lane_[i];
    const kit_lane_t &k = src_[i].kit->lane[src_[i].lane];
    cut(l);
    if (!k.samples || !l.level) return;
    if (k.choke)
        for (int j = 0; j < KIT_LANES; j++)
            if (j != i && lane_[j].active && lane_[j].choke == k.choke) cut(lane_[j]);
    const float v = static_cast<float>(clampi(velocity, 1, 127)) * (1.f / 127.f);
    const float level = static_cast<float>(l.level) * (1.f / 100.f);
    l.data = reinterpret_cast<const uint8_t *>(src_[i].kit) + k.offset;
    l.samples = k.samples;
    l.next = 0;
    l.dec = adpcm_t{0, 0};
    l.s0 = decode(l);
    l.s1 = decode(l);
    l.frac = 0.f;
    l.gain = level * level * (0.25f + 0.75f * v * v) * kFull;
    l.env = 1.f;
    l.sweepEnv = 1.f;
    l.lp = 0.f;
    l.holdLeft = 0;
    l.order = ++clock_;
    l.choke = k.choke;
    l.active = 1;
}

extern "C" void gb_drum_send(int i, int send) {
    if (i < 0 || i >= KIT_LANES) return;
    const float u = static_cast<float>(clampi(send, 0, 127)) * (1.f / 127.f);
    lane_[i].sendTo = u * u;
}

extern "C" int gb_drums_sending(void) {
    for (const Lane &l : lane_)
        if (l.sendTo > 0.f || l.sendNow > 0.f) return 1;
    return 0;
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

// __restrict: the outputs are no part of a lane, so its fields need not be read again after every sample written
extern "C" void gb_drums_render(float *__restrict out, float *__restrict to_delay, int n) {
    for (Lane &l : lane_) {
        if (!l.active && l.tail == 0.f) {
            l.sendNow = l.sendTo;                // silent: nothing to smooth
            continue;
        }
        float rate = l.rate;
        for (int i = 0; i < n; i++) {
            float y = 0.f;
            if (l.active) {
                if (l.semis != 0.f) {            // the sweep: the pitch looked up every 16 samples
                    if ((i & 15) == 0) rate = l.rate * std::exp2(l.semis * l.sweepEnv * (1.f / 12.f));
                    l.sweepEnv *= l.sweepCoef;
                }
                y = shape(l, l.s0 + (l.s1 - l.s0) * l.frac) * l.gain * l.env;
                l.env *= l.envCoef;
                l.frac += rate;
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
            if (to_delay) {
                l.sendNow += (l.sendTo - l.sendNow) * 0.005f;
                to_delay[i] += (y + l.tail) * l.sendNow;
            }
            l.tail *= kDeclick;
        }
        if (std::fabs(l.tail) < 1e-5f) l.tail = 0.f;
    }
}
