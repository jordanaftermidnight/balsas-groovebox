// SPDX-License-Identifier: GPL-3.0-or-later
// Sine from a 1024-point table with linear interpolation (error under 0.0001). On the FM-1 the library's sine is a
// software routine, several times slower; the build's <cmath> shim sends std::sin and std::cos here, so Balsas stays
// as it is. gb_init fills the table.
#pragma once
#include "shim/floor.h"

extern "C" float gb_sine_table[1025];

inline float gb_table_sin(float x) {
    const float t = x * 162.974661726f;                  // 1024 / (2 pi)
    const float f = gb_shim::floorInline(t);
    const int i = static_cast<int>(f) & 1023;
    return gb_sine_table[i] + (t - f) * (gb_sine_table[i + 1] - gb_sine_table[i]);
}
