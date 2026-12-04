// SPDX-License-Identifier: GPL-3.0-or-later
// What the part views draw, through a rectangle callback. Each redraw paints a pixel at most once: painting it
// twice shows as flicker, because drawing is slow while the audio is busy. The caller clears the screen when it
// changes from one view to another. No hardware access.
#ifndef SCREENS_H
#define SCREENS_H
#include <stdint.h>

#define COL_WHITE 0xFFFFu
#define COL_BLACK 0x0000u
#define COL_PURPLE 0x7AD7u
#define COL_GREY 0x39C7u
#define COL_GREEN 0x07E0u

#define SCREEN_X 20u
#define SCREEN_TOP 14u                           // below the part squares
#define SCREEN_PAD_Y 120u
#define SCREEN_KIT_Y 160u
#define SCREEN_BAR_W 198u

typedef void (*rect_fn)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t colour);

static void screen_part_squares(rect_fn rect, uint32_t place) {
    uint32_t i;
    for (i = 0; i < 4u; i++)
        rect(SCREEN_X + i * 20u, 4, 12, 8, i == place ? COL_WHITE : COL_BLACK);
}

static void screen_bar(rect_fn rect, uint32_t row, int value, uint16_t colour) {
    uint32_t y = 20u + row * 24u, w = 2u + (uint32_t)value * (SCREEN_BAR_W - 2u) / 127u;
    rect(SCREEN_X, y, w, 12, colour);
    if (w < SCREEN_BAR_W)
        rect(SCREEN_X + w, y, SCREEN_BAR_W - w, 12, COL_BLACK);
}

// A synth part: seven bars, and 1..3 squares for the filter mode.
static void screen_synth(rect_fn rect, uint32_t place, const int value[7], int mode) {
    uint32_t i;
    screen_part_squares(rect, place);
    for (i = 0; i < 7u; i++)
        screen_bar(rect, i, value[i], COL_WHITE);
    for (i = 0; i < 3u; i++)
        rect(SCREEN_X + i * 20u, 196, 12, 12, (int)i <= mode ? COL_WHITE : COL_BLACK);
}

// The drums: one lane's four knob settings (green while SEL shows the second layer); the eight lanes; the kits.
static void screen_drums(rect_fn rect, uint32_t place, const uint8_t value[4], int lane, int kit, int kits, int sel) {
    int i;
    screen_part_squares(rect, place);
    for (i = 0; i < 4; i++)
        screen_bar(rect, (uint32_t)i, value[i], sel ? COL_GREEN : COL_WHITE);
    for (i = 0; i < 8; i++)
        rect(SCREEN_X + (uint32_t)i * 25u, SCREEN_PAD_Y, 20, 20, i == lane ? COL_WHITE : COL_GREY);
    for (i = 0; i < 8; i++)
        rect(SCREEN_X + (uint32_t)i * 25u, SCREEN_KIT_Y, 20, 20,
             i >= kits ? COL_PURPLE : i == kit ? COL_GREEN : COL_GREY);
}

#endif
