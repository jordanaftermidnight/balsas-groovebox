// SPDX-License-Identifier: GPL-3.0-or-later
// The lights follow the panel (leds.h): fm1_led and fm1_led_dim for the scan in TIMER5.
// Part of controls.inc (included from it, in main.c's single translation unit).

// The lights follow the panel (leds.h). The scan in TIMER5 shows fm1_led (lit) and fm1_led_dim (the glow), one bit a
// light in the columns and rows of FM1_KEYMAP.
// What the lights should be now, from the panel's state (also used by the host demo, which draws them)
static void leds_state(leds_t *out)
{
    led_in_t in;
    uint32_t col;
    in.keys = fm1_in.notes;
    in.buttons = fm1_in.buttons;
    in.part_place = (int)part_place_of(selected);
    in.page = panel.page;
    in.octave = oct.octave;
    in.mono = patches[2].mono;
    in.home = home_showing(&home, ms);
    in.current = current_slot;
    in.blink = (int)((ms >> 8) & 1u);
    in.sets = 0;
    for (col = 1; col < STORE_OBJECTS; col++)
        in.sets |= (uint8_t)((slot_used[col] != 0) << (col - 1u));
    in.scaling = scaling;
    in.seq = panel.page == PG_SEQ;
    in.running = seq_running;
    in.steps = se_lights(&stepedit, &pattern, seq_track());
    in.valid = se_valid(&stepedit, &pattern, seq_track());
    in.arp_on = selected != MIDI_DRUMS && selected < SQ_SYNTHS && arps[selected].set.mode != AM_OFF;
    in.rec = seqrec.armed ? (uint8_t)(seq_running || ci.on ? 1 : 2) : 0;
    in.cursor_plus1 = 0;
    if (in.rec == 2) {
        const int at = (int)seqrec.cursor - stepedit.page * 16;
        in.cursor_plus1 = (uint8_t)(at >= 0 && at < 16 ? at + 1 : 0);
    }
    in.lane_plus1 = selected == MIDI_DRUMS ? (uint8_t)(stepedit.lane + 1) : 0;
    in.playhead = -1;
    if (seq_running) {                               // the step key of the page that is playing
        const int at = (int)(player.pos[seq_track()] / SQ_STEP_TICKS) - stepedit.page * 16;
        in.playhead = (int8_t)(at >= 0 && at < 16 ? at : -1);
    }
    leds_work(&in, out);
}

static void leds_poll(void)
{
    static leds_t shown;
    leds_t now;
    uint32_t col, row;
    leds_state(&now);
    if (now.lit == shown.lit && now.glow == shown.glow)
        return;
    shown = now;
    for (col = 0; col < FM1_NCOL; col++) {
        uint8_t lit = 0, glow = 0;
        for (row = 1; row < 5u; row++) {
            int id = FM1_KEYMAP[row][col];
            if (id < 0)
                continue;
            lit |= (uint8_t)(((now.lit >> id) & 1u) << row);
            glow |= (uint8_t)(((now.glow >> id) & 1u) << row);
        }
        if (col == 8u) {                            // row PA5, column 8: PLAY's green light, not in FM1_KEYMAP
            lit |= (uint8_t)(((now.lit >> LED_PLAY_GREEN) & 1u) << 1);
            glow |= (uint8_t)(((now.glow >> LED_PLAY_GREEN) & 1u) << 1);
        }
        fm1_led[col] = lit;
        fm1_led_dim[col] = glow;
    }
}
