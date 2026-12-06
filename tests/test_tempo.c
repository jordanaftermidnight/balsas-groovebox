// SPDX-License-Identifier: GPL-3.0-or-later
// The tempo: MIDI clock (24 a beat) from one of two inputs, or the knob; and the delay's note values.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../firmware/midi_logic.h"
#include "../firmware/tempo.h"

static tempo_t t;
static uint32_t now;                              // microseconds
static float changes_from;
static int changes;

// clocks at bpm for ms milliseconds, each moved by up to +-jitter microseconds
static void clocks(float bpm, int ms, int source, int jitter) {
    const double step = 2500000.0 / bpm;
    double at = 0;
    while (at < ms * 1000.0) {
        const int j = jitter ? rand() % (2 * jitter + 1) - jitter : 0;
        tempo_clock(&t, now + (uint32_t)(at + j), source);
        if (tempo_bpm(&t) != changes_from) { changes_from = tempo_bpm(&t); changes++; }
        at += step;
    }
    now += (uint32_t)at;
}
static int near(float bpm, float within) { return fabsf(tempo_bpm(&t) - bpm) <= within; }
static void fresh(void) { tempo_init(&t, 120); now = 1000000; srand(1); }

static void follows_120_with_jitter(void) {
    fresh();
    tempo_set(&t, 90);
    clocks(120, 5000, 1, 3000);
    changes = 0;
    clocks(120, 5000, 1, 3000);
    assert(near(120, 0.5f) && changes <= 2 && tempo_external(&t, now));
}
static void follows_a_tempo_change(void) {
    fresh();
    clocks(120, 5000, 1, 0);
    clocks(90, 4000, 1, 0);
    assert(near(90, 1.f));
    clocks(40, 8000, 1, 0);
    assert(near(40, 0.5f));
    clocks(240, 4000, 1, 1400);
    assert(near(240, 1.5f));
}
static void one_source_only(void) {
    fresh();
    for (int i = 0; i < 480; i++) {               // both inputs carry the same 120: not 240
        tempo_clock(&t, now, 1);
        tempo_clock(&t, now + 700, 2);
        now += 20833;
    }
    assert(near(120, 0.5f));
    now += 600000;                                // the first falls silent: the other may take over
    clocks(100, 5000, 2, 0);
    assert(near(100, 0.5f) && tempo_external(&t, now));
}
static void burst_and_gap_do_not_jump(void) {
    fresh();
    clocks(120, 5000, 1, 0);
    for (int i = 0; i < 10; i++) tempo_clock(&t, now + i * 100, 1);        // bunched
    now += 15000;
    float far_ = 0;
    for (int i = 0; i < 200; i++) {
        tempo_clock(&t, now, 1);
        now += 20833;
        far_ = fabsf(tempo_bpm(&t) - 120) > far_ ? fabsf(tempo_bpm(&t) - 120) : far_;
    }
    assert(far_ <= 0.5f);
    now += 100000;                                // a hole: clocks lost
    for (int i = 0; i < 200; i++) {
        tempo_clock(&t, now, 1);
        now += 20833;
        assert(near(120, 0.5f));
    }
}
static void stopped_clock_holds_and_the_knob_takes_over(void) {
    fresh();
    clocks(97.4f, 5000, 1, 0);
    const float held = tempo_bpm(&t);
    now += 5000000;
    assert(!tempo_external(&t, now) && tempo_bpm(&t) == held && t.manual == 120);
    tempo_knob(&t, 1, now);
    assert(tempo_bpm(&t) == 98.f && t.manual == 98);
}
static void the_knob(void) {
    fresh();
    tempo_knob(&t, 5, now);
    assert(tempo_bpm(&t) == 125.f && t.manual == 125);
    tempo_knob(&t, -500, now);
    assert(t.manual == 40);
    tempo_knob(&t, 500, now);
    assert(t.manual == 240);
    clocks(100, 3000, 1, 0);
    tempo_knob(&t, -3, now);
    assert(near(100, 0.5f) && t.manual == 240);   // ignored, and the clock never changes what is saved
    tempo_set(&t, 80);                            // a set loaded meanwhile: kept, but the clock leads
    assert(near(100, 0.5f) && t.manual == 80);
}
// once the clock has stopped, a loaded set brings its own tempo; the held one stays until then
static void a_stopped_clock_gives_way_to_a_loaded_set(void) {
    fresh();
    clocks(100, 3000, 1, 0);
    tempo_idle(&t, now);                          // still running: nothing happens
    assert(tempo_external(&t, now));
    now += 700000;
    tempo_idle(&t, now);
    assert(near(100, 0.5f) && !tempo_external(&t, now));
    now += 0xFFFFFFFFu - 600000u;                 // an hour on: the timer has come round
    assert(!tempo_external(&t, now));
    tempo_set(&t, 83);
    assert(tempo_bpm(&t) == 83.f);
}
// As on the unit: a clock is read at the next audio half (2902 us). A tick lost, an extra one, or a muted moment that
// delivers several together must leave a settled tempo where it was.
enum { LOST, STRAY, MUTED };
static void a_bad_clock_leaves_the_tempo_alone(void) {
    const float bpm[4] = {80, 120, 174, 240};
    for (int fault = LOST; fault <= MUTED; fault++)
        for (int b = 0; b < 4; b++)
            for (int run = 0; run < 40; run++) {
                tempo_init(&t, 100);
                srand((unsigned)(run + 1));
                const double step = 2500000.0 / bpm[b], start = 1000000.0 + rand() % 2902;
                float settled = 0, worst = 0;
                for (int k = 0; k < 900; k++) {
                    double at = start + k * step + (rand() % 2001 - 1000);
                    if (k == 400 && fault == LOST) continue;
                    if (k == 400 && fault == STRAY) tempo_clock(&t, (uint32_t)((at - step / 2) / 2902) * 2902u, 1);
                    if (fault == MUTED && at >= start + 400 * step && at < start + 400 * step + 60000)
                        at = start + 400 * step + 60000;           // all delivered when the audio returns
                    tempo_clock(&t, (uint32_t)(at / 2902) * 2902u, 1);
                    if (k == 399) settled = tempo_bpm(&t);
                    if (k >= 400 && fabsf(tempo_bpm(&t) - settled) > worst) worst = fabsf(tempo_bpm(&t) - settled);
                }
                assert(fabsf(settled - bpm[b]) <= 0.005f * bpm[b]);
                assert(worst <= 0.5f);
            }
}
static void time_wraps(void) {
    fresh();
    now = 0xFFFFFFFFu - 2000000u;
    clocks(133, 6000, 2, 0);
    assert(near(133, 0.5f) && tempo_external(&t, now));
}
static void note_values(void) {
    int playing = -1;
    assert(fabsf(tempo_delay_seconds(120, 7, &playing) - 0.375f) < 1e-5f && playing == 7);
    assert(fabsf(tempo_delay_seconds(40, 10, &playing) - 3.f) < 1e-5f && playing == 10);
    assert(fabsf(tempo_delay_seconds(40, 9, &playing) - 2.25f) < 1e-5f && playing == 9);
    assert(fabsf(tempo_delay_seconds(25, 10, &playing) - 2.4f) < 1e-5f && playing == 8);
    assert(fabsf(tempo_delay_seconds(25, 9, &playing) - 1.8f) < 1e-5f && playing == 7);
    for (float bpm = 1; bpm < 400; bpm += 0.7f)
        for (int i = -2; i < 14; i++) {
            const float s = tempo_delay_seconds(bpm, i, &playing);
            assert(s > 0.f && s <= 3.f && playing >= 0 && playing < FX_TIMES);
        }
}
static void clock_bytes_are_reported_and_break_nothing(void) {
    midi_parser_t p = {0, 0, 0};
    midi_msg_t m;
    assert(midi_byte(&p, 0x90, &m) == 0 && midi_byte(&p, 60, &m) == 0);
    assert(midi_byte(&p, 0xF8, &m) == 2 && midi_byte(&p, 0xFE, &m) == 0);
    assert(midi_byte(&p, 100, &m) == 1 && m.status == 0x90 && m.d1 == 60 && m.d2 == 100);
    assert(midi_usb_realtime(0x0000F80Fu) == 2 && midi_usb_realtime(0x0000FA0Fu) == 3 && !midi_usb_realtime(0x64003C09u | 0x9000u));
}

// every clock of the leading input is counted, whatever the tempo window does with it; the other input's are not
static void clocks_are_counted(void) {
    fresh();
    for (int i = 0; i < 10; i++) { tempo_clock(&t, now, 1); tempo_clock(&t, now + 500, 2); now += 20833; }
    assert(t.clocks == 10);
    for (int i = 0; i < 10; i++) { tempo_clock(&t, now, 1); now += 100; }            /* a bunch: odd for the tempo, still counted */
    assert(t.clocks == 20);
    now += 700000;                                                                    /* the other input takes over */
    tempo_clock(&t, now, 2); tempo_clock(&t, now + 20000, 2);
    assert(t.clocks == 22);
}
int main(void) {
    clocks_are_counted();
    follows_120_with_jitter();
    follows_a_tempo_change();
    one_source_only();
    burst_and_gap_do_not_jump();
    stopped_clock_holds_and_the_knob_takes_over();
    the_knob();
    a_stopped_clock_gives_way_to_a_loaded_set();
    a_bad_clock_leaves_the_tempo_alone();
    time_wraps();
    note_values();
    clock_bytes_are_reported_and_break_nothing();
    puts("tempo: ok");
    return 0;
}
