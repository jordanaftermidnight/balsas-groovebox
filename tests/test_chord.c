// SPDX-License-Identifier: GPL-3.0-or-later
// Chords built on one key.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/chord.h"

static void every_type_has_its_intervals(void) {
    static const int iv[CH_COUNT][4] = {{0}, {0, 4, 7}, {0, 3, 7}, {0, 4, 7, 10}, {0, 3, 7, 10}, {0, 4, 7, 11}, {0, 2, 7}, {0, 5, 7}, {0, 3, 6}, {0, 7}};
    static const int n[CH_COUNT] = {1, 3, 3, 4, 4, 4, 3, 3, 3, 2};
    for (int t = 0; t < CH_COUNT; t++) {
        uint8_t out[4] = {0};
        assert(chord_notes(t, 60, out) == n[t]);
        for (int i = 0; i < n[t]; i++) assert(out[i] == 60 + iv[t][i]);
    }
}
static void notes_above_127_are_left_out(void) {
    uint8_t out[4];
    assert(chord_notes(CH_MAJ, 125, out) == 1 && out[0] == 125);              // 129 and 132 do not exist
    assert(chord_notes(CH_MAJ, 120, out) == 3 && out[2] == 127);
    assert(chord_notes(CH_7, 127, out) == 1 && out[0] == 127);
    assert(chord_notes(CH_MAJ, 0, out) == 3 && out[0] == 0);
}
static void bad_type_or_root_gives_the_root_alone(void) {
    uint8_t out[4];
    assert(chord_notes(-1, 60, out) == 1 && out[0] == 60 && chord_notes(CH_COUNT, 60, out) == 1 && out[0] == 60 && chord_notes(99, 61, out) == 1 && out[0] == 61);
    assert(chord_notes(CH_MIN, 300, out) == 1 && out[0] == 127);              // a root past the range is brought into it
    assert(chord_notes(CH_MIN, -5, out) >= 1 && out[0] == 0);
}
static void names_are_short_and_distinct(void) {
    for (int a = 0; a < CH_COUNT; a++) {
        assert(strlen(chord_name(a)) >= 1 && strlen(chord_name(a)) <= 5);
        for (int b = a + 1; b < CH_COUNT; b++) assert(strcmp(chord_name(a), chord_name(b)));
    }
    assert(!strcmp(chord_name(CH_OFF), "OFF") && !strcmp(chord_name(CH_5), "5") && !strcmp(chord_name(CH_SUS2), "SUS2"));
    assert(strlen(chord_name(-1)) && strlen(chord_name(99)));
}
int main(void) {
    every_type_has_its_intervals(); notes_above_127_are_left_out(); bad_type_or_root_gives_the_root_alone(); names_are_short_and_distinct();
    puts("chord: ok");
    return 0;
}
