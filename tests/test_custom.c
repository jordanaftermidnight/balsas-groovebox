// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include "../firmware/custom.h"

static void identity_is_the_kit_as_it_is(void) {
    uint8_t m[8][2];
    custom_identity(m, 2);
    for (int l = 0; l < 8; l++) assert(m[l][0] == 2 && m[l][1] == l);
    custom_identity(m, 99);
    assert(m[0][0] == 7);
}
static void turning_walks_through_every_lane_of_every_kit(void) {
    uint8_t m[8][2];
    custom_identity(m, 0);
    int seen = 0;
    while (custom_turn(m, 3, 1, 4)) seen++;                    /* four kits: from (0,3) to the very last (3,7) */
    assert(m[3][0] == 3 && m[3][1] == 7 && seen == 4 * 8 - 1 - 3);
    assert(!custom_turn(m, 3, 1, 4));                           /* stops at the end */
    while (custom_turn(m, 3, -1, 4)) {}
    assert(m[3][0] == 0 && m[3][1] == 0 && !custom_turn(m, 3, -1, 4));
    assert(m[0][0] == 0 && m[0][1] == 0 && m[7][1] == 7);       /* the other lanes were not touched */
    custom_turn(m, 0, 1, 4); custom_turn(m, 0, 1, 4);
    assert(m[0][0] == 0 && m[0][1] == 2);
    for (int i = 0; i < 6; i++) custom_turn(m, 0, 1, 4);        /* past lane 7: the next kit's first */
    assert(m[0][0] == 1 && m[0][1] == 0);
}
static void a_kit_that_went_is_stepped_back_into_the_list(void) {
    uint8_t m[8][2];
    custom_identity(m, 0);
    m[5][0] = 4; m[5][1] = 2;                                   /* the uploaded kit, now removed: only 4 kits (0..3) */
    assert(custom_turn(m, 5, -1, 4) && m[5][0] == 3 && m[5][1] == 7);   /* turning down lands on the list's last lane */
    m[5][0] = 4; m[5][1] = 2;
    assert(!custom_turn(m, 5, 1, 4) || (m[5][0] == 3 && m[5][1] == 7));
    assert(!custom_turn(m, 5, 1, 0) && !custom_turn(m, 9, 1, 4) && !custom_turn(m, -1, 1, 4));   /* no kits, a bad lane */
}
static void clamp_keeps_a_damaged_map_in_range(void) {
    uint8_t m[8][2];
    custom_identity(m, 0);
    m[2][0] = 200; m[4][1] = 200;
    custom_clamp(m);
    assert(m[2][0] == 0 && m[4][1] == 4);
}
int main(void) {
    identity_is_the_kit_as_it_is();
    turning_walks_through_every_lane_of_every_kit();
    a_kit_that_went_is_stepped_back_into_the_list();
    clamp_keeps_a_damaged_map_in_range();
    puts("custom: ok");
    return 0;
}
