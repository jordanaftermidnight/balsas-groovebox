// SPDX-License-Identifier: GPL-3.0-or-later
// Key and scale, and which input note holds which sounding note. Key 0 is the lowest F (note 53).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/audio_logic.h"
#include "../firmware/scale.h"

static const int MASKS[12][13] = {   // the intervals of each scale from its root, -1 ends
    {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, -1}, {0, 2, 4, 5, 7, 9, 11, -1}, {0, 2, 3, 5, 7, 8, 10, -1}, {0, 2, 3, 5, 7, 9, 10, -1},
    {0, 2, 4, 7, 9, -1}, {0, 3, 5, 7, 10, -1}, {0, 3, 5, 6, 7, 10, -1}, {0, 2, 4, 6, 8, 10, -1}, {0, 2, 3, 5, 7, 8, 11, -1},
    {0, 1, 3, 5, 7, 8, 10, -1}, {0, 2, 4, 6, 7, 9, 11, -1}, {0, 2, 4, 5, 7, 9, 10, -1}};
static int white(int key) { int s = key % 12; return !(s == 1 || s == 3 || s == 5 || s == 8 || s == 10); }

static void the_scales_are_these_twelve(void) {
    for (int sc = 0; sc < SCALE_COUNT; sc++) {
        scaling_t s = {0, (uint8_t)sc, SCALE_SNAP};
        for (int n = 0; n < 12; n++) {
            int in = 0;
            for (int i = 0; MASKS[sc][i] >= 0; i++) in |= MASKS[sc][i] == n;
            assert(scale_has(&s, 60 + n) == in);
        }
    }
    assert(SCALE_COUNT == 12 && !strcmp(scale_name(0), "CHROMATIC") && !strcmp(scale_name(4), "PENT MAJ") && !strcmp(scale_name(11), "MIXOLYDIAN"));
    assert(!strcmp(key_name(0), "C") && !strcmp(key_name(10), "A#"));
}
static void chromatic_changes_nothing(void) {
    for (int mode = 0; mode < 2; mode++) {
        scaling_t s = {3, 0, (uint8_t)mode};
        for (int n = 0; n < 128; n++) assert(scale_snap(&s, n) == n);
        for (int k = 0; k < 27; k++) assert(scale_key(&s, k, 0) == 53 + k && scale_key(&s, k, 1) == 65 + k);
    }
}
static void snap_to_c_minor(void) {
    scaling_t s = {0, 2, SCALE_SNAP};
    assert(scale_snap(&s, 61) == 60 && scale_snap(&s, 66) == 65 && scale_snap(&s, 70) == 70 && scale_snap(&s, 64) == 63);
}
static void tie_goes_down(void) {
    scaling_t s = {0, 7, SCALE_SNAP};                       // whole tone: every odd note is between two
    assert(scale_snap(&s, 61) == 60 && scale_snap(&s, 63) == 62);
}
static void ends_stay_in_range(void) {
    for (int key = 0; key < 12; key++)
        for (int sc = 0; sc < SCALE_COUNT; sc++) {
            scaling_t s = {(uint8_t)key, (uint8_t)sc, SCALE_SNAP};
            for (int n = 0; n < 128; n++) {
                const int o = scale_snap(&s, n);
                assert(o >= 0 && o <= 127 && scale_has(&s, o) && o - n <= 2 && n - o <= 2);
            }
        }
}
static void fold_walks_the_scale_on_white_keys(void) {
    scaling_t s = {0, 2, SCALE_FOLD};                       // C minor: the first white key is the C at 60
    const int want[8] = {60, 62, 63, 65, 67, 68, 70, 72};
    int w = 0;
    for (int k = 0; k < 27 && w < 8; k++)
        if (white(k)) assert(scale_key(&s, k, 0) == want[w++]);
    assert(scale_key(&s, 0, -1) == 48 && scale_key(&s, 0, 1) == 72);
    scaling_t f = {5, 1, SCALE_FOLD};                       // F major: the lowest key, note 53, is the root
    assert(scale_key(&f, 0, 0) == 53 && scale_key(&f, 2, 0) == 55);
}
static void fold_black_keys_are_silent(void) {
    scaling_t s = {0, 1, SCALE_FOLD};
    for (int k = 0; k < 27; k++) assert(white(k) ? scale_key(&s, k, 0) >= 0 : scale_key(&s, k, 0) == -1);
    assert(scale_key(&s, -1, 0) == -1 && scale_key(&s, 27, 0) == -1);
}
static void every_key_stays_in_scale_and_range(void) {
    for (int key = 0; key < 12; key++)
        for (int sc = 1; sc < SCALE_COUNT; sc++)
            for (int mode = 0; mode < 2; mode++)
                for (int oct = -3; oct <= 3; oct++)
                    for (int k = 0; k < 27; k++) {
                        scaling_t s = {(uint8_t)key, (uint8_t)sc, (uint8_t)mode};
                        const int n = scale_key(&s, k, oct);
                        if (n >= 0) assert(n <= 127 && scale_has(&s, n));
                    }
}
static void release_stops_what_the_press_started(void) {
    notemap_t m;
    notemap_reset(&m);
    assert(notemap_on(&m, 61, 60) == 60);
    assert(notemap_off(&m, 61) == 60);                      // whatever the scale is by now
    assert(notemap_off(&m, 61) == -1);
}
static void shared_note_stays_until_last_release(void) {
    notemap_t m;
    notemap_reset(&m);
    notemap_on(&m, 60, 60); notemap_on(&m, 61, 60);
    assert(notemap_off(&m, 60) == -1);                      // 61 still holds it
    assert(notemap_off(&m, 61) == 60);
}
static void a_press_repeated_or_silent_is_harmless(void) {
    notemap_t m;
    notemap_reset(&m);
    assert(notemap_on(&m, 60, -1) == -1 && notemap_off(&m, 60) == -1);
    notemap_on(&m, 60, 60); notemap_on(&m, 60, 60);
    assert(notemap_off(&m, 60) == 60 && notemap_off(&m, 60) == -1);
    assert(notemap_on(&m, 200, 60) == -1 && notemap_off(&m, -1) == -1 && notemap_off(&m, 500) == -1);
    assert(notemap_off(&m, 3) == -1);                       // never pressed
}

int main(void) {
    the_scales_are_these_twelve();
    chromatic_changes_nothing();
    snap_to_c_minor();
    tie_goes_down();
    ends_stay_in_range();
    fold_walks_the_scale_on_white_keys();
    fold_black_keys_are_silent();
    every_key_stays_in_scale_and_range();
    release_stops_what_the_press_started();
    shared_note_stays_until_last_release();
    a_press_repeated_or_silent_is_harmless();
    puts("scale: ok");
    return 0;
}
