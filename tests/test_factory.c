// SPDX-License-Identifier: GPL-3.0-or-later
// The factory reset gesture: EDIT + HOME + SAVE held from power on for 3 s.
#include <assert.h>
#include <stdio.h>
#include "../firmware/reset_gesture.h"

#define ALL ((1u << FR_EDIT) | (1u << FR_HOME) | (1u << FR_SAVE))

static void held_three_seconds_from_power_on_goes(void) {
    factory_t f = {0, 0};
    assert(factory_step(&f, ALL, 100) == 3);                      // the count shows at once: 3, 2, 1
    assert(factory_step(&f, ALL, 1100) == 2 && factory_step(&f, ALL, 2100) == 1);
    assert(factory_step(&f, ALL, 3099) == 1 && factory_step(&f, ALL, 3100) == FR_GO);
}
static void letting_go_cancels(void) {
    factory_t f = {0, 0};
    factory_step(&f, ALL, 100); factory_step(&f, ALL, 2500);
    assert(factory_step(&f, 0, 2600) == 0);
    assert(factory_step(&f, ALL, 2700) == 3);                     // a new hold starts again from 3
    assert(factory_step(&f, (1u << FR_EDIT) | (1u << FR_HOME), 3000) == 0);       // one button less: cancelled
}
static void another_button_cancels_and_only_the_first_seconds_count(void) {
    factory_t f = {0, 0};
    factory_step(&f, ALL, 100);
    assert(factory_step(&f, ALL | 1u, 500) == 0);                 // OCT- as well: not this gesture
    f = (factory_t){0, 0};
    assert(factory_step(&f, ALL, FR_WINDOW_MS + 1) == 0);          // held later in the session: never
    f = (factory_t){0, 0};
    assert(factory_step(&f, ALL, FR_WINDOW_MS - 100) == 3);       // started inside the window...
    assert(factory_step(&f, ALL, FR_WINDOW_MS + 3000) == FR_GO);  // ...and may finish after it
}
static void a_stuck_go_does_not_repeat(void) {
    factory_t f = {0, 0};
    factory_step(&f, ALL, 0);
    assert(factory_step(&f, ALL, 3500) == FR_GO);
    assert(factory_step(&f, ALL, 3600) == 0);                     // it is done once; holding on does nothing more
    assert(factory_step(&f, 0, 3700) == 0 && factory_step(&f, ALL, FR_WINDOW_MS + 500) == 0);   // and not by a re-press after the window
}
int main(void) {
    held_three_seconds_from_power_on_goes(); letting_go_cancels(); another_button_cancels_and_only_the_first_seconds_count(); a_stuck_go_does_not_repeat();
    puts("reset gesture: ok");
    return 0;
}
