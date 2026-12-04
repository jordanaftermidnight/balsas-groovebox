// SPDX-License-Identifier: GPL-3.0-or-later
// The panel: the 27 keys play the selected part. PRESETS selects the part (instrument parts 2, 3, 4: the three
// squares at the top). K1..K4 cutoff, resonance, attack, release; ALGORITHM timbre (colour with FX held); SELECT
// filter envelope. FX tapped cycles the filter mode. The pot is volume.
// HOME tapped changes the view (sound bars / slots). HOME held shows the slots, and the first eight white keys are
// slots 1..8: release to load, hold 1.5 s to save.
// PRESETS steps through drums, part 2, 3, 4 (four squares). On the drums the first eight white keys hit the lanes;
// K1 level, K2 tune, K3 decay of the lane last hit; ALGORITHM chooses the kit.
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
static uint32_t last_lane;                          // the drum lane the knobs edit

static const uint8_t PART_ORDER[4] = {MIDI_DRUMS, 0, 1, 2};   // as PRESETS and the squares show them
static uint32_t part_place(int part)
{
    uint32_t i;
    for (i = 0; i < 3u && PART_ORDER[i] != part; i++)
        ;
    return i;
}

static void draw_bar(uint32_t row, int value)
{
    uint32_t y = 20u + row * 24u, w = 2u + (uint32_t)value * 196u / 127u;
    lcd_rect(20, y, w, 12, WHT);
    if (w < 198u)
        lcd_rect(20 + w, y, 198u - w, 12, BLK);
}

// the drums: level, tune, decay of one lane; below them the eight lanes, then the kits
static void draw_drums(void)
{
    uint32_t i;
    for (i = 0; i < 3u; i++)
        draw_bar(i, drum_lane[last_lane][i]);
    for (i = 3; i < P_COUNT; i++)
        lcd_rect(20, 20u + i * 24u, 198, 12, PURPLE);
    for (i = 0; i < KIT_LANES; i++)
        lcd_rect(20u + i * 25u, 120, 20, 20, i == last_lane ? WHT : GREY);
    for (i = 0; i < kit_count; i++)
        lcd_rect(20u + i * 25u, 160, 20, 20, i == drum_kit ? GRN : GREY);
}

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
    for (i = 0; i < 4u; i++)
        lcd_rect(20u + i * 20u, 4, 12, 8, i == part_place(selected) ? WHT : BLK);
    if (selected == MIDI_DRUMS) {
        lcd_rect(20, 196, 56, 12, PURPLE);
        draw_drums();
        return;
    }
    lcd_rect(20, 120, 200, 20, PURPLE);              // what the drum view left, between the bars
    lcd_rect(20, 160, 200, 20, PURPLE);
    for (i = 0; i < P_COUNT; i++)
        draw_bar(i, *patch_field(selected, (int)i));
    for (i = 0; i < 3u; i++)
        lcd_rect(20u + i * 20u, 196, 12, 12, i <= (uint32_t)patches[selected].mode ? WHT : BLK);
}

static void select_part(int part)
{
    uint32_t i;
    if (part == selected)
        return;
    for (i = 0; i < 27u; i++)                        // keys still down belong to the old part: let them go
        if (selected != MIDI_DRUMS && (keys.held & (1u << i)))
            part_off(selected, KEY_BASE_NOTE + (int)i);
    selected = part;
    screen_dirty = 1;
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
        if (selected == MIDI_DRUMS) {
            int lane = slot_of_key((int)i);
            if ((pressed & (1u << i)) && lane >= 0) {
                uint32_t f = irq_save();
                gb_drum_hit(lane, 100);
                irq_restore(f);
                last_lane = (uint32_t)lane;
                changed = 1;
            }
            continue;
        }
        if (released & (1u << i))
            part_off(selected, KEY_BASE_NOTE + (int)i);
        if (pressed & (1u << i))
            part_on(selected, KEY_BASE_NOTE + (int)i, 100);
    }
    for (i = 0; i < FM1_NENC; i++) {
        int32_t s = fm1_enc_take(i);
        if (!s)
            continue;
        if (i == ENC_PART) {
            int place = (int)part_place(selected) + (s > 0 ? 1 : -1), before = selected;
            select_part(PART_ORDER[place < 0 ? 0 : place > 3 ? 3 : place]);
            if (selected != before)
                state_changed = 1;
        } else if (selected == MIDI_DRUMS) {
            if (i >= 2u && i <= 4u) {                // K1..K3
                drum_change(last_lane, i - 2u, knob_apply(drum_lane[last_lane][i - 2u], (int)s));
                changed = 1;
            } else if (i == 1u) {                    // ALGORITHM
                kit_select((int)drum_kit + (s > 0 ? 1 : -1));
                changed = 1;
            }
        } else {
            int p = knob_route(i, fx);
            if (p != P_NONE) {
                patch_change(selected, p, knob_apply(*patch_field(selected, p), (int)s));
                turned = changed = 1;
            }
        }
    }
    if (shift_step(&fx_button, fx, turned) && selected != MIDI_DRUMS) {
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
