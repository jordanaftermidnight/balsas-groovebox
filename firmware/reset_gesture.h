// SPDX-License-Identifier: GPL-3.0-or-later
// The factory reset gesture: EDIT, HOME and SAVE held together for 3 seconds, started within the first 10 seconds after
// power on. Nothing else may be held. No hardware access, no C library.
#ifndef RESET_GESTURE_H
#define RESET_GESTURE_H
#include <stdint.h>

#define FR_EDIT 6                                  // button bits as in panel.h (BT_EDIT, BT_HOME, BT_SAVE)
#define FR_HOME 8
#define FR_SAVE 9
#define FR_HOLD_MS 3000u
#define FR_WINDOW_MS 10000u
#define FR_GO 99

typedef struct { uint32_t since; uint8_t holding; } factory_t;

// Call often with the buttons held and the time in ms since power on. 0: nothing; 3, 2, 1: seconds still to hold; FR_GO once.
static int factory_step(factory_t *f, uint32_t buttons, uint32_t now) {
    const uint32_t all = (1u << FR_EDIT) | (1u << FR_HOME) | (1u << FR_SAVE);
    uint32_t held;
    if (buttons != all) {                          // let go, or something else touched: cancelled
        f->holding = 0;
        return 0;
    }
    if (!f->holding) {
        if (now > FR_WINDOW_MS)
            return 0;                              // only a hold that starts at power on
        f->holding = 1;
        f->since = now;
    }
    if (f->holding == 2)
        return 0;                                  // done: once
    held = now - f->since;
    if (held >= FR_HOLD_MS) {
        f->holding = 2;
        return FR_GO;
    }
    return 3 - (int)(held / 1000u);
}

#endif
