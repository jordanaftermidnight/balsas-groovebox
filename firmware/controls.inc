// SPDX-License-Identifier: GPL-3.0-or-later
// The panel: 27 keys play voice 0. K1..K4 cutoff, resonance, attack, release; ALGORITHM timbre (colour with FX
// held); SELECT filter envelope; PRESETS is kept for presets. FX tapped cycles the filter mode. The pot is volume.
#define BTN_FX 2u

static gb_patch_t patch;
static keys_t keys = {0, -1};
static shift_t fx_button;
static uint32_t last_pot_ms;

static int *const knob_param[P_COUNT] = {&patch.cutoff, &patch.resonance, &patch.attack, &patch.release,
                                         &patch.timbre, &patch.color, &patch.fenv_amount};

static void patch_send(void)
{
    uint32_t f = irq_save();
    gb_set_patch(&patch);
    irq_restore(f);
}

static void controls_init(void)
{
    gb_default_patch(&patch);
}

// One bar per setting, top to bottom in knob_param's order (cutoff, resonance, attack, release, timbre, colour,
// filter envelope), and 1..3 squares for the filter mode (low, band, high).
static void controls_draw(void)
{
    uint32_t i;
    for (i = 0; i < P_COUNT; i++) {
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
    uint32_t i;
    int fx = (int)((fm1_in.buttons >> BTN_FX) & 1u);
    int turned = 0, changed = 0, note = keys_step(&keys, fm1_in.notes);
    if (note >= 0)
        note_on(0, note);
    else if (note == KEYS_OFF)
        note_off(0);
    for (i = 0; i < FM1_NENC; i++) {
        int32_t s = fm1_enc_take(i);
        int p = knob_route(i, fx);
        if (s && p != P_NONE) {
            *knob_param[p] = knob_apply(*knob_param[p], (int)s);
            turned = changed = 1;
        }
    }
    if (shift_step(&fx_button, fx, turned)) {
        patch.mode = (patch.mode + 1) % 3;
        changed = 1;
    }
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
