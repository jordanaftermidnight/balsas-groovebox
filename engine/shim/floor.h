// SPDX-License-Identifier: GPL-3.0-or-later
// floor without the library call: floorf is software on the FM-1. |x| >= 2^23 (and inf, NaN) is already integral.
#pragma once
namespace gb_shim {
inline float floorInline(float x) {
    if (!(x > -8388608.f && x < 8388608.f)) return x;
    const float t = static_cast<float>(static_cast<int>(x));
    return t > x ? t - 1.f : t;
}
}
