// SPDX-License-Identifier: GPL-3.0-or-later
// ADSR stepped once per control block: linear attack, exponential decay and release.
#pragma once
#include <cmath>

namespace gb {

struct Adsr {
    enum Stage { IDLE, ATTACK, DECAY, RELEASE };
    float value = 0.f, attackStep = 1.f, decayCoef = 1.f, releaseCoef = 1.f, sustain = 1.f;
    Stage stage = IDLE;

    // times in seconds (decay and release: to within 1 % of the target)
    void set(float a, float d, float s, float r, float stepsPerSecond) {
        attackStep = a * stepsPerSecond > 1.f ? 1.f / (a * stepsPerSecond) : 1.f;
        decayCoef = coef(d * stepsPerSecond);
        releaseCoef = coef(r * stepsPerSecond);
        sustain = s;
    }
    void gate(bool on) {
        if (on) stage = ATTACK;
        else if (stage != IDLE) stage = RELEASE;
    }
    float step() {
        if (stage == ATTACK) {
            value += attackStep;
            if (value >= 1.f) { value = 1.f; stage = DECAY; }
        } else if (stage == DECAY) {
            value += (sustain - value) * decayCoef;
        } else if (stage == RELEASE) {
            value -= value * releaseCoef;
            if (value < 0.001f) { value = 0.f; stage = IDLE; }
        }
        return value;
    }
    bool active() const { return stage != IDLE; }

  private:
    static float coef(float steps) { return steps > 1.f ? 1.f - std::exp(-4.6f / steps) : 1.f; }
};

}  // namespace gb
