// SPDX-License-Identifier: GPL-3.0-or-later
// The panel: 27 keys play voice 0, encoders edit the sound, one button cycles the filter mode, the pot is volume.
#define BTN_FILTER_MODE 2u                           // the first button that is not OCT- / OCT+

static gb_patch_t patch;
static keys_t keys = {0, -1};
static uint32_t last_buttons, last_pot_ms;

static void patch_send(void)
{
    uint32_t f = irq_save();
    gb_set_patch(&patch);
    irq_restore(f);
}

static int *const knob_param[FM1_NENC] = {&patch.timbre, &patch.color, &patch.cutoff, &patch.resonance,
                                          &patch.fenv_amount, &patch.attack, &patch.release};

static void controls_init(void)
{
    gb_default_patch(&patch);
}

// One bar per encoder, in the order of knob_param (top to bottom: timbre, colour, cutoff, resonance, filter
// envelope, attack, release), and 1..3 squares for the filter mode (low, band, high).
static void controls_draw(void)
{
    uint32_t i;
    for (i = 0; i < FM1_NENC; i++) {
        uint32_t y = 20u + i * 24u, w = 2u + (uint32_t)*knob_param[i] * 196u / 127u;
        lcd_rect(20, y, w, 12, WHT);
        if (w < 198u)
            lcd_rect(20 + w, y, 198u - w, 12, BLK);
    }
    for (i = 0; i < 3u; i++)
        lcd_rect(20u + i * 20u, 196, 12, 12, i <= (uint32_t)patch.mode ? WHT : BLK);
}

static void controls_poll(uint32_t now)
{
    uint32_t i, buttons = fm1_in.buttons;
    int changed = 0, note = keys_step(&keys, fm1_in.notes);
    if (note >= 0)
        note_on(0, note);
    else if (note == KEYS_OFF)
        note_off(0);
    for (i = 0; i < FM1_NENC; i++) {
        int32_t s = fm1_enc_take(i);
        if (s) {
            *knob_param[i] = knob_apply(*knob_param[i], (int)s);
            changed = 1;
        }
    }
    if (buttons & ~last_buttons & (1u << BTN_FILTER_MODE)) {
        patch.mode = (patch.mode + 1) % 3;
        changed = 1;
    }
    last_buttons = buttons;
    if (changed) {
        patch_send();
        controls_draw();
    }
    if (now - last_pot_ms >= 20u) {
        int32_t adc = fm1_adc_read(FM1_ADC_MASTER);
        last_pot_ms = now;
        if (adc >= 0)
            audio_gain = pot_gain(adc);
    }
}
