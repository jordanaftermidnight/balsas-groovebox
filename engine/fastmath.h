// SPDX-License-Identifier: GPL-3.0-or-later
// exp2, exp and tan in a few FPU multiplies. On the FM-1 the library's are software routines (exp2f goes through the
// whole of powf), and the voices call them every block. tests/test_fastmath.cpp holds their error. The build's <cmath>
// shim sends std::exp2, std::exp and std::fabs here, so Balsas stays as it is.
#pragma once
#include <stdint.h>

inline float gb_exp2f(float x) {
    if (!(x > -126.f)) return 0.f;                       // also what is not a number
    if (x > 127.f) x = 127.f;
    const int i = static_cast<int>(x + (x >= 0.f ? 0.5f : -0.5f));
    const float f = (x - static_cast<float>(i)) * 0.69314718056f;     // within +-0.347: e^f by its series
    const float p = 1.f + f * (1.f + f * (0.5f + f * (0.16666667f + f * (0.041666668f + f * (0.0083333338f
                    + f * 0.0013888889f)))));
    union { uint32_t u; float f; } two;
    two.u = static_cast<uint32_t>(i + 127) << 23;
    return p * two.f;
}

inline float gb_expf(float x) { return gb_exp2f(x * 1.44269504089f); }

// for 0 .. about 1.45: sine over cosine, each by its series
inline float gb_tanf(float x) {
    const float s = x * x;
    const float sine = x * (1.f + s * (-0.16666667f + s * (0.0083333338f + s * (-0.00019841270f + s * 2.7557319e-6f))));
    const float cosine = 1.f + s * (-0.5f + s * (0.041666668f + s * (-0.0013888889f + s * (2.4801587e-5f
                         + s * -2.7557319e-7f))));
    return sine / cosine;
}
