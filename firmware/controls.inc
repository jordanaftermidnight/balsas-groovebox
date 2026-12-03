// SPDX-License-Identifier: GPL-3.0-or-later
// The panel: the 27 keys play the selected part. PRESETS selects the part (instrument parts 2, 3, 4: the three
// squares at the top). K1..K4 cutoff, resonance, attack, release; ALGORITHM timbre (colour with FX held); SELECT
// filter envelope. FX tapped cycles the filter mode. The pot is volume.
#define BTN_FX 2u
#define ENC_PART 6u

static keys_t keys;
static shift_t fx_button;
static uint32_t last_pot_ms;

// 1..3 squares at the top: the selected part. One bar per setting, top to bottom (cutoff, resonance, attack, release,
// timbre, colour, filter envelope), and 1..3 squares at the bottom for the filter mode (low, band, high).
static void controls_draw(void)
{
    uint32_t i;
    for (i = 0; i < GB_PARTS; i++)
        lcd_rect(20u + i * 20u, 4, 12, 8, i == (uint32_t)selected ? WHT : BLK);
    for (i = 0; i < P_COUNT; i++) {
        uint32_t y = 20u + i * 24u, w = 2u + (uint32_t)*patch_field(selected, (int)i) * 196u / 127u;
        lcd_rect(20, y, w, 12, WHT);
        if (w < 198u)
            lcd_rect(20 + w, y, 198u - w, 12, BLK);
    }
    for (i = 0; i < 3u; i++)
        lcd_rect(20u + i * 20u, 196, 12, 12, i <= (uint32_t)patches[selected].mode ? WHT : BLK);
}

static void select_part(int part)
{
    uint32_t i;
    part = part < 0 ? 0 : part >= GB_PARTS ? GB_PARTS - 1 : part;
    if (part == selected)
        return;
    for (i = 0; i < 27u; i++)                        // keys still down belong to the old part: let them go
        if (keys.held & (1u << i))
            part_off(selected, KEY_BASE_NOTE + (int)i);
    selected = part;
}

static void controls_poll(uint32_t now)
{
    uint32_t i, released, pressed = keys_changed(&keys, fm1_in.notes, &released);
    int fx = (int)((fm1_in.buttons >> BTN_FX) & 1u);
    int turned = 0, changed = 0;
    for (i = 0; i < 27u; i++) {
        if (released & (1u << i))
            part_off(selected, KEY_BASE_NOTE + (int)i);
        if (pressed & (1u << i))
            part_on(selected, KEY_BASE_NOTE + (int)i, 100);
    }
    for (i = 0; i < FM1_NENC; i++) {
        int32_t s = fm1_enc_take(i);
        int p = knob_route(i, fx);
        if (s && i == ENC_PART) {
            int before = selected;
            select_part(selected + (s > 0 ? 1 : -1));
            if (selected != before)
                screen_dirty = 1;
        } else if (s && p != P_NONE) {
            patch_change(selected, p, knob_apply(*patch_field(selected, p), (int)s));
            turned = changed = 1;
        }
    }
    if (shift_step(&fx_button, fx, turned)) {
        patch_change(selected, P_MODE, (patches[selected].mode + 1) % 3);
        changed = 1;
    }
    if (changed || screen_dirty) {                   // screen_dirty: MIDI changed the sound on show
        screen_dirty = 0;
        controls_draw();
    }
    if (now - last_pot_ms >= 20u) {
        int32_t adc = fm1_adc_read(FM1_ADC_MASTER);
        last_pot_ms = now;
        if (adc >= 0)
            audio_gain = pot_gain(adc);
    }
}
