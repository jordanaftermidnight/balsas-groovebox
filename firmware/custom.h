// SPDX-License-Identifier: GPL-3.0-or-later
// The custom kit: each of the eight lanes plays a lane of any kit. The map is (kit, lane) for each lane; the kits are in the
// instrument's list (the built-in ones, then the uploaded one). Pure logic: no hardware, no libc.
#ifndef CUSTOM_H
#define CUSTOM_H
#include <stdint.h>

#define KIT_CUSTOM 0xFFu                           // the value of the saved kit number when the custom kit plays
#define CU_LANES 8

// The map as the kit `kit` has it: every lane its own.
static void custom_identity(uint8_t map[CU_LANES][2], int kit) {
    int l;
    for (l = 0; l < CU_LANES; l++) {
        map[l][0] = (uint8_t)(kit < 0 ? 0 : kit > 7 ? 7 : kit);
        map[l][1] = (uint8_t)l;
    }
}

// A map out of range (a damaged record): back to what it can be. A kit that is not in the list stays: its lane is silent
// until the kit is there again.
static void custom_clamp(uint8_t map[CU_LANES][2]) {
    int l;
    for (l = 0; l < CU_LANES; l++) {
        if (map[l][0] > 7)
            map[l][0] = 0;
        if (map[l][1] > 7)
            map[l][1] = (uint8_t)l;
    }
}

// The source of a lane stepped through all the lanes of all the kits (kit by kit): dir +1 or -1, `kits` kits in the list.
// 1 = it moved.
static int custom_turn(uint8_t map[CU_LANES][2], int lane, int dir, int kits) {
    int at, to;
    if (lane < 0 || lane >= CU_LANES || kits < 1)
        return 0;
    at = (int)map[lane][0] * CU_LANES + (int)map[lane][1];
    if (at >= kits * CU_LANES)                      // pointing past the list (a kit that went): the end of it
        at = kits * CU_LANES - 1 + (dir > 0 ? 0 : 1);
    to = at + (dir > 0 ? 1 : -1);
    if (to < 0 || to >= kits * CU_LANES)
        return 0;
    map[lane][0] = (uint8_t)(to / CU_LANES);
    map[lane][1] = (uint8_t)(to % CU_LANES);
    return 1;
}
#endif
