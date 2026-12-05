// SPDX-License-Identifier: GPL-3.0-or-later
// A low-frequency oscillator stepped once per control block: 0 triangle, 1 saw (rising), 2 square, 3 sample and hold.
// All waves are within -1..1. A zeroed Lfo is ready to use.
#pragma once
#include <stdint.h>

namespace gb {

struct Lfo {
    float phase, held;
    uint32_t seed;

    float step(int wave, float hz, float stepsPerSecond) {
        const float p = phase;
        float v;
        if (wave == 0) v = p < 0.25f ? 4.f * p : p < 0.75f ? 2.f - 4.f * p : 4.f * p - 4.f;
        else if (wave == 1) v = p < 0.5f ? 2.f * p : 2.f * p - 2.f;
        else if (wave == 2) v = p < 0.5f ? 1.f : -1.f;
        else v = held;
        phase += hz / stepsPerSecond;
        if (phase >= 1.f) {
            phase -= 1.f;
            if (phase >= 1.f) phase = 0.f;
            seed = seed * 1664525u + 1013904223u;
            held = static_cast<float>(static_cast<int>(seed >> 16) - 32768) * (1.f / 32768.f);
        }
        return v;
    }
};

}  // namespace gb
