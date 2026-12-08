// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include "../firmware/countin.h"

static void one_bar_clicks_four_times_and_ends_after_four_beats(void) {
    countin_t c;
    int clicks = 0, accents = 0, ended = 0, ticks = 0, k;
    ci_begin(&c, 1);
    assert(c.on && ci_beats_left(&c) == 4);
    while (c.on) {
        const int e = ci_tick(&c, &k);
        ticks++;
        clicks += k != 0;
        accents += k == 2;
        ended += e;
    }
    assert(ticks == 4 * 96 && clicks == 4 && accents == 1 && ended == 1);
}
static void two_bars_click_eight_times_with_an_accent_on_each_bar(void) {
    countin_t c;
    int clicks = 0, accents = 0, k;
    ci_begin(&c, 2);
    assert(ci_beats_left(&c) == 8);
    while (c.on) {
        ci_tick(&c, &k);
        clicks += k != 0;
        accents += k == 2;
    }
    assert(clicks == 8 && accents == 2);
}
static void the_first_tick_clicks_and_the_beats_count_down(void) {
    countin_t c;
    int k, seen[9] = {0};
    ci_begin(&c, 2);
    ci_tick(&c, &k);
    assert(k == 2);                                // the downbeat sounds at once
    while (c.on) {
        seen[ci_beats_left(&c)]++;
        ci_tick(&c, &k);
    }
    for (k = 1; k <= 8; k++) assert(seen[k] > 0);
    assert(ci_beats_left(&c) == 0);
}
static void off_and_out_of_range_bars(void) {
    countin_t c;
    int k;
    ci_begin(&c, 0);
    assert(!c.on && ci_tick(&c, &k) == 0 && k == 0);
    ci_begin(&c, -3);
    assert(!c.on);
    ci_begin(&c, 9);                                // more than the most: the most
    assert(c.on && ci_beats_left(&c) == 8);
    ci_cancel(&c);
    assert(!c.on && ci_beats_left(&c) == 0 && ci_tick(&c, &k) == 0);
}
int main(void) {
    one_bar_clicks_four_times_and_ends_after_four_beats();
    two_bars_click_eight_times_with_an_accent_on_each_bar();
    the_first_tick_clicks_and_the_beats_count_down();
    off_and_out_of_range_bars();
    puts("countin: ok");
    return 0;
}
