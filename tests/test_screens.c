// SPDX-License-Identifier: GPL-3.0-or-later
// A redraw must not paint a pixel and then paint it again another colour: on the unit that shows as flicker.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/screens.h"

static int px[240][240];                     // -1: untouched in this redraw
static int repaints;
static void rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) {
    assert(x + w <= 240 && y + h <= 240 && w && h);
    for (uint32_t j = y; j < y + h; j++)
        for (uint32_t i = x; i < x + w; i++) {
            if (px[j][i] >= 0 && px[j][i] != c) repaints++;
            px[j][i] = c;
        }
}
static void fresh(void) { memset(px, 0xFF, sizeof px); repaints = 0; }

static void drum_view_paints_each_pixel_once(void) {
    for (int lane = 0; lane < 8; lane++)
        for (int kits = 0; kits <= 8; kits++) {
            fresh();
            const uint8_t v[4] = {127, 64, 0, 5};
            screen_drums(rect, 0, v, lane, kits ? kits - 1 : 0, kits, kits & 1);
            assert(!repaints);
            assert(px[SCREEN_PAD_Y + 2][SCREEN_X + (uint32_t)lane * 25u + 2] == COL_WHITE);
        }
}
static void synth_view_paints_each_pixel_once(void) {
    const int v[7] = {0, 20, 40, 60, 80, 100, 127};
    for (int mode = 0; mode < 3; mode++) {
        fresh();
        screen_synth(rect, 2, v, mode);
        assert(!repaints);
    }
}
static void part_squares_are_four(void) {
    fresh();
    screen_synth(rect, 1, (const int[7]){0}, 0);
    for (int i = 0; i < 4; i++) assert(px[6][SCREEN_X + i * 20 + 2] == (i == 1 ? COL_WHITE : COL_BLACK));
}
int main(void) {
    drum_view_paints_each_pixel_once();
    synth_view_paints_each_pixel_once();
    part_squares_are_four();
    puts("screens: ok");
    return 0;
}
