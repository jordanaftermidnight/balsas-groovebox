// SPDX-License-Identifier: GPL-3.0-or-later
// The fast exp2, exp and tan the unit uses in place of the library's: how far they are from it.
#include <cassert>
#include <cmath>
#include <cstdio>
#include "fastmath.h"

static float worst(float (*fast)(float), double (*ref)(double), float from, float to) {
    float w = 0.f;
    for (int i = 0; i <= 200000; i++) {
        const float x = from + (to - from) * static_cast<float>(i) / 200000.f;
        const double r = ref(x);
        const float e = static_cast<float>(std::fabs((fast(x) - r) / (r == 0.0 ? 1.0 : r)));
        w = e > w ? e : w;
    }
    return w;
}

int main() {
    assert(worst(gb_exp2f, std::exp2, -30.f, 30.f) < 1e-6f);          // pitch: under 0.002 cent
    assert(worst(gb_expf, std::exp, -20.f, 10.f) < 3e-6f);
    assert(worst(gb_tanf, std::tan, 0.0005f, 1.4138f) < 1e-4f);       // the filter: 0.45 pi is the highest it asks for
    assert(gb_exp2f(0.f) == 1.f && gb_exp2f(1.f) == 2.f && gb_exp2f(-1.f) == 0.5f && gb_tanf(0.f) == 0.f);
    assert(gb_exp2f(-1000.f) == 0.f && gb_exp2f(-INFINITY) == 0.f && gb_exp2f(NAN) == 0.f);
    assert(gb_exp2f(1000.f) > 1e37f && std::isfinite(gb_exp2f(INFINITY)) && std::isfinite(gb_expf(1e9f)));
    std::puts("fastmath: ok");
    return 0;
}
