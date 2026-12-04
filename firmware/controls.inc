// SPDX-License-Identifier: GPL-3.0-or-later
// The panel: the 27 keys play the selected part. PRESETS selects the part (instrument parts 2, 3, 4: the three
// squares at the top). K1..K4 cutoff, resonance, attack, release; ALGORITHM timbre (colour with FX held); SELECT
// filter envelope. FX tapped cycles the filter mode. The pot is volume.
// HOME tapped changes the view (sound bars / slots). HOME held shows the slots, and the first eight white keys are
// slots 1..8: release to load, hold 1.5 s to save.
#define BTN_FX 2u
#define ENC_PART 6u
#define BTN_HOME 8u
#define FLASH_MS 600u                              // how long a slot shows what happened

static keys_t keys;
static shift_t fx_button;
static uint32_t last_pot_ms;
static home_t home;
static int view, view_shown;                        // 0 sound bars, 1 slots
static int flash_slot;                              // a slot showing a result: green done, red failed
static uint16_t flash_color;
static uint32_t flash_until;

// 1..3 squares at the top: the selected part. One bar per setting, top to bottom (cutoff, resonance, attack, release,
// timbre, colour, filter envelope), and 1..3 squares at the bottom for the filter mode (low, band, high).
static void draw_slots(uint32_t now)
{
    int o;
    for (o = 1; o < STORE_OBJECTS; o++) {            // two rows of four
        uint32_t x = 30u + (uint32_t)((o - 1) % 4) * 48u, y = 70u + (uint32_t)((o - 1) / 4) * 48u;
        uint16_t col = slot_used[o] ? WHT : GREY;
        if (o == current_slot)
            col = GRN;
        if (o == pending.slot && ((now >> 7) & 1u))  // waiting for silence: blinking
            col = BLK;
        if (o == flash_slot)
            col = flash_color;
        lcd_rect(x, y, 36, 36, col);
    }
}

static void controls_draw(void)
{
    uint32_t i;
    if (view_shown) {
        draw_slots(ms);
        return;
    }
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

static void slot_flash(int slot, uint16_t color, uint32_t now)
{
    flash_slot = slot;
    flash_color = color;
    flash_until = now + FLASH_MS;
}

static void slot_load(int slot, uint32_t now)
{
    state_t s;
    if (!flash_ok || !store_load(&st_io, slot, &s)) {
        slot_flash(slot, RED, now);                  // nothing there
        return;
    }
    select_part(s.selected);                         // releases keys held on the old part
    state_apply(&s);
    current_slot = (uint8_t)slot;
    state_changed = 1;
    slot_flash(slot, GRN, now);
}

// HOME: view, load, save. Returns 1 if the slot view needs drawing again.
static int home_poll(uint32_t now)
{
    static uint32_t blink;
    int slot = -1, redraw = 0, shown;
    int down = (int)((fm1_in.buttons >> BTN_HOME) & 1u);
    switch (home_step(&home, down, fm1_in.notes, now, &slot)) {
    case HOME_VIEW:
        view ^= 1;
        break;
    case HOME_LOAD:
        slot_load(slot + 1, now);
        redraw = 1;
        break;
    case HOME_SAVE: {
        state_t s;
        state_capture(&s);                           // the sound as it is now; written when nothing sounds
        pending_request(&pending, slot + 1, &s);
        redraw = 1;
        break;
    }
    }
    {
        state_t s;
        int o = pending_take(&pending, gb_active(), &s);
        if (o) {
            if (state_write(o, &s)) {
                slot_flash(o, RED, ms);
            } else {
                current_slot = (uint8_t)o;
                state_changed = 1;                   // the autosave remembers the slot in use
                slot_flash(o, GRN, ms);
            }
            redraw = 1;
        }
    }
    if (flash_slot && (int32_t)(now - flash_until) >= 0) {
        flash_slot = 0;
        redraw = 1;
    }
    if (pending.slot && (now >> 7) != blink) {
        blink = now >> 7;
        redraw = 1;
    }
    shown = slots_visible(down, view, pending.slot, flash_slot);
    if (shown != view_shown) {
        view_shown = shown;
        lcd_rect(0, 0, 240, 240, PURPLE);
        controls_draw();
        return 0;
    }
    return redraw && view_shown;
}

static void controls_poll(uint32_t now)
{
    uint32_t i, released, pressed = keys_changed(&keys, fm1_in.notes, &released);
    int fx = (int)((fm1_in.buttons >> BTN_FX) & 1u);
    int turned = 0, changed = 0;
    if ((fm1_in.buttons >> BTN_HOME) & 1u)
        pressed = 0;                                 // with HOME held the keys choose slots, they do not play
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
                screen_dirty = state_changed = 1;
        } else if (s && p != P_NONE) {
            patch_change(selected, p, knob_apply(*patch_field(selected, p), (int)s));
            turned = changed = 1;
        }
    }
    if (shift_step(&fx_button, fx, turned)) {
        patch_change(selected, P_MODE, (patches[selected].mode + 1) % 3);
        changed = 1;
    }
    if (home_poll(now))
        changed = 1;
    if (changed || screen_dirty) {                   // screen_dirty: MIDI changed the sound on show
        screen_dirty = 0;
        controls_draw();
    }
    {
        uint32_t f = irq_save();
        int c = state_changed;
        state_changed = 0;
        irq_restore(f);
        store_autosave(c, now);
    }
    if (now - last_pot_ms >= 20u) {
        int32_t adc = fm1_adc_read(FM1_ADC_MASTER);
        last_pot_ms = now;
        if (adc >= 0)
            audio_gain = pot_gain(adc);
    }
}
