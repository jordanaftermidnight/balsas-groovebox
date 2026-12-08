// SPDX-License-Identifier: GPL-3.0-or-later
// Which lights are on (the board has off, a dim glow and fully lit). White keys and buttons glow; black keys are dark
// until held. Held things, the open page, a shifted octave, and with EDIT the current part and voice mode are fully
// lit. Include after panel.h. No hardware access.
#ifndef LEDS_H
#define LEDS_H
#include <stdint.h>
#include "stepedit.h"

#define LED_COUNT 42                             // 0..13 the buttons, 14..40 the keys from the lowest F, then:
#define LED_PLAY_GREEN 41                        // PLAY/STOP's second light (row PA5, column 8; found on the unit)
#define LED_PLAY_RED 12                          // its first: kept dark until the sequencer
#define LED_KEY(n) (14 + (n))

typedef struct {
    uint32_t keys, buttons;                      // held
    int part_place;                              // 0 drums, 1..5 parts 2..6
    int page, octave, mono;                      // mono: part 4's voice mode
    int home, current, blink;                    // HOME held; the set in use (1..8, 0 none); its blink phase
    uint8_t sets;                                // one bit a set that holds something
    scaling_t scaling;
    uint16_t steps, valid;                       // the step view: bit i = step key i is on; is inside the length
    int8_t playhead;                             // the playing step key, -1 none
    uint8_t seq, running, lane_plus1;            // the step view is open; the sequencer runs; the drum lane + 1
    uint8_t arp_on;                              // this part's arpeggiator is on
    uint8_t rec, cursor_plus1;                   // REC: 0 off, 1 armed while running, 2 step record; its cursor step key + 1
} led_in_t;
typedef struct { uint64_t lit, glow; } leds_t;

static void leds_work(const led_in_t *in, leds_t *out) {
    static const uint8_t part_key[6] = {1, 3, 5, 8, 10, 13};  // OP1..OP6
    uint64_t lit = 0, glow = 0;
    int n, i;
    for (n = 0; n < 27; n++) {
        int s = n % 12, black = s == 1 || s == 3 || s == 5 || s == 8 || s == 10;
        if (in->home) {                          // the first eight white keys: the sets; the rest dark
            int set = slot_of_key(n);
            if (set >= 0 && (in->sets >> set & 1u) && (set + 1 != in->current || in->blink))
                lit |= (uint64_t)1 << LED_KEY(n);
            continue;
        }
        if (in->seq) {                           // the step view: the white keys are the steps
            const int step = se_step_of_key(n);
            if (step >= 0) {
                int on = (in->steps >> step) & 1;
                if (in->playhead == step || (in->rec == 2 && in->cursor_plus1 == step + 1 && in->blink))
                    on = !on;                    // the playing step shows the opposite of its state
                if (!((in->valid >> step) & 1))
                    ;                            // past the lane's length: dark
                else if (on)
                    lit |= (uint64_t)1 << LED_KEY(n);
                else
                    glow |= (uint64_t)1 << LED_KEY(n);
            } else if (in->lane_plus1 && se_lane_of_key(n) == in->lane_plus1 - 1) {
                lit |= (uint64_t)1 << LED_KEY(n);
            }
            if (in->keys & (1u << n))
                lit |= (uint64_t)1 << LED_KEY(n);
            continue;
        }
        if (!in->scaling.scale || (in->buttons & (1u << BT_EDIT))) {
            if (!black)
                glow |= (uint64_t)1 << LED_KEY(n);
        } else if (in->scaling.mode == SCALE_FOLD) {      // the white keys play the scale; the root stands out
            int note = scale_key(&in->scaling, n, 0);
            if (note >= 0 && note % 12 == in->scaling.key)
                lit |= (uint64_t)1 << LED_KEY(n);
            else if (note >= 0)
                glow |= (uint64_t)1 << LED_KEY(n);
        } else if ((KEY_BASE_NOTE + n) % 12 == in->scaling.key) {
            lit |= (uint64_t)1 << LED_KEY(n);
        } else if (scale_has(&in->scaling, KEY_BASE_NOTE + n)) {
            glow |= (uint64_t)1 << LED_KEY(n);
        }
        if (in->keys & (1u << n))
            lit |= (uint64_t)1 << LED_KEY(n);
    }
    for (i = 0; i < 14; i++) {
        glow |= (uint64_t)1 << i;
        if (in->buttons & (1u << i))
            lit |= (uint64_t)1 << i;
    }
    if (in->page == PG_ENV_AMP || in->page == PG_ENV_FILTER)
        lit |= (uint64_t)1 << BT_ENV;
    else if (in->page == PG_LFO)
        lit |= (uint64_t)1 << BT_LFO;
    else if (in->page >= PG_SENDS && in->page <= PG_CHORUS)
        lit |= (uint64_t)1 << BT_FX;
    else if (in->page == PG_FILTER)
        lit |= (uint64_t)1 << BT_SEL;
    else if (in->page == PG_SAVE)
        lit |= (uint64_t)1 << BT_SAVE;
    else if (in->page == PG_GLO)
        lit |= (uint64_t)1 << BT_GLO;
    else if (in->page == PG_SEQ || in->page == PG_SONG)
        lit |= (uint64_t)1 << BT_SEQ;
    if (panel_arp_page(in->page) || in->arp_on)
        lit |= (uint64_t)1 << BT_ARP;
    if (in->rec == 1 || (in->rec == 2 && in->blink))      // REC is red while armed, and blinks in step record
        lit |= (uint64_t)1 << BT_REC;
    if (in->octave < 0)
        lit |= (uint64_t)1 << BT_OCT_DOWN;
    else if (in->octave > 0)
        lit |= (uint64_t)1 << BT_OCT_UP;
    if (in->buttons & (1u << BT_EDIT)) {
        static const uint8_t other[3] = {15, 20, 22};         // PIT, MONO, POLY
        for (i = 0; i < 6; i++) {
            glow |= (uint64_t)1 << LED_KEY(part_key[i]);
            if (i == in->part_place)
                lit |= (uint64_t)1 << LED_KEY(part_key[i]);
        }
        for (i = 0; i < 3; i++)
            glow |= (uint64_t)1 << LED_KEY(other[i]);
        if (in->page == PG_PITCH)
            lit |= (uint64_t)1 << LED_KEY(15);
        if (in->part_place == 3)
            lit |= (uint64_t)1 << LED_KEY(in->mono ? 20 : 22);
    }
    // PLAY/STOP rests and answers in green
    if ((lit & ((uint64_t)1 << LED_PLAY_RED)) || in->running)       // pressed, or the sequencer runs
        lit |= (uint64_t)1 << LED_PLAY_GREEN;
    glow |= (uint64_t)1 << LED_PLAY_GREEN;
    lit &= ~((uint64_t)1 << LED_PLAY_RED);
    glow &= ~((uint64_t)1 << LED_PLAY_RED);
    out->lit = lit;
    out->glow = glow & ~lit;
}

#endif
