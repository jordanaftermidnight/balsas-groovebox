// SPDX-License-Identifier: GPL-3.0-or-later
// Two-pole state-variable filter, zero-delay (trapezoidal) form as published by V. Zavalishin and A. Simper.
#pragma once
#include <cmath>
#include "fastmath.h"

namespace gb {

enum FilterMode { LOWPASS, BANDPASS, HIGHPASS };

struct Svf {
    float ic1, ic2, k, a1, a2, a3;

    void reset() { ic1 = ic2 = 0.f; }

    // res 0..1: damping from 2 (no peak) to 0.05 (sharp, still stable)
    void set(float hz, float res, float sr) {
        if (!(hz > 20.f)) hz = 20.f;
        if (hz > 0.45f * sr) hz = 0.45f * sr;
        if (!(res > 0.f)) res = 0.f;
        if (res > 1.f) res = 1.f;
        const float g = gb_tanf(3.14159265f * hz / sr);
        k = 2.f - 1.95f * res;
        a1 = 1.f / (1.f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    float tick(float in, FilterMode m) {
        const float v3 = in - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.f * v1 - ic1;
        ic2 = 2.f * v2 - ic2;
        return m == LOWPASS ? v2 : m == BANDPASS ? v1 : in - k * v1 - v2;
    }
};

// 0..127 -> 20 Hz .. 18 kHz, equal ratios per step
inline float cutoffHz(int v) {
    return 20.f * std::exp(static_cast<float>(v) * (6.80239476f / 127.f));   // ln(900)
}

}  // namespace gb
