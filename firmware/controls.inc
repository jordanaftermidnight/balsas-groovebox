// SPDX-License-Identifier: GPL-3.0-or-later
// The panel (panel.h says what everything means; this applies it). Home: K1..K4 cutoff, resonance, timbre, colour,
// SELECT filter envelope, PRESETS the part's sound. ENV, LFO and FX open their pages, HOME goes back. EDIT held turns
// the black keys into functions (part, pitch page, voice mode). OCT- / OCT+ shift the keys.
// HOME held shows the sets: the first eight white keys load them. SAVE opens the menu: save, load, clear or init a sound, a
// set or a pattern. ARP, SEQ and PLAY/STOP are the arpeggiator and the sequencer. On the drums the first
// eight white keys hit the lanes, K1..K4 shape the lane last hit (a second layer with SEL), PRESETS picks the kit.
#define FLASH_MS 600u                              // how long a slot shows what happened
#define NOTE_MS 1500u                              // how long the screen says a sound was not saved

static keys_t keys;
static notemap_t key_map;                           // what each key started, so it can stop it
static oct_t oct;
static panel_t panel;
static uint32_t buttons_was;
static uint32_t last_pot_ms;
static home_t home;
static int view_shown;                              // the slots are on show
static int flash_slot;                              // a slot showing a result: green done, red failed
static uint16_t flash_color;
static uint32_t flash_until;
static uint32_t last_lane;                          // the drum lane the knobs edit
static int sel_shown;                               // the drum screen shows the SEL layer
static view_t shown_view, want_view;
static uint32_t save_failed_until;
static uint32_t undo_wait_until;                    // undo refused: another set is still to be written
static uint32_t draw_us_max;                        // the longest redraw, for the console

// the track the step view edits: the selected part, or the drums
static int seq_track(void) { return selected == MIDI_DRUMS ? SQ_DRUMS : selected; }

static void seq_key(int down, int key, int note)      // main loop
{
    uint32_t f = irq_save();
    if (down)
        se_key_down(&stepedit, &pattern, seq_track(), key, note);
    else
        se_key_up(&stepedit, &pattern, seq_track(), key);
    seq_release_locked(seq_track());                  // a step may have gone: no lock stays on for it
    pattern_touched();
    irq_restore(f);
}

static int seq_length(void) { return pattern.length[seq_track()]; }

// The pattern is replaced (a set loaded, the bank, init, undo): the notes and locks of the old one go with it.
// Call inside an irq_save stretch.
static void pattern_replaced_locked(void)
{
    seq_unlock = 0x1FFFu;
    stepedit.held = stepedit.acted = 0;
    se_page(&stepedit, 0, pattern.length[seq_track()]);
    seqrec.cursor = 0;
}

// len > 0: unpack that; 0: an empty pattern. The old one is kept for undo. 1 = done, 0 = the bytes were no pattern
// (then the old one stays).
static int pattern_load_packed(const uint8_t *p, int len)
{
    uint32_t f;
    int ok = 1;
    pu_keep(&pat_undo, &pattern);
    f = irq_save();
    if (len > 0)
        ok = pp_unpack(&pattern, p, len);
    else
        sq_clear(&pattern);
    if (!ok && pat_undo.len > 0)
        pp_unpack(&pattern, pat_undo.data, pat_undo.len);
    pattern_replaced_locked();
    irq_restore(f);
    pattern_touched();
    return ok;
}

// the previous pattern back, or (pressed again) the one it replaced. 1 = something changed
static int pattern_undo(void)
{
    const int n = pat_undo.len > 0 ? pp_pack(&pattern, pat_buf, PP_MAX) : 0;   // before the interrupts stop
    uint32_t f = irq_save();
    const int ok = pu_swap_packed(&pat_undo, &pattern, pat_buf, n);
    if (ok)
        pattern_replaced_locked();
    irq_restore(f);
    if (ok)
        pattern_touched();
    return ok;
}

// the pattern as it is now becomes the undo step (EDIT + SEQ brings it back)
static void pattern_keep_for_undo(void) { pu_keep(&pat_undo, &pattern); }

// a set's pattern, from where its write still waits or from the flash; none stored: the pattern stays as it is
static void pattern_load_set(int slot)
{
    if (pending.slot == slot && !pending.clear && pending_patlen > 0) {
        pattern_load_packed(pending_pat, pending_patlen);
        return;
    }
    if (flash_ok) {
        const int n = pat_read(&st_io, PAT_SET1 + slot - 1, pat_buf, (int)sizeof pat_buf);
        if (n > 0)
            pattern_load_packed(pat_buf, n);
    }
}

// the step held in the step view (its number in the lane), -1 if none or beyond the lane
static int seq_held_step(void)
{
    int i;
    for (i = 0; i < 16; i++)
        if ((stepedit.held >> i) & 1u) {
            const int step = stepedit.page * 16 + i;
            return step < pattern.length[seq_track()] ? step : -1;
        }
    return -1;
}

// a change to the held step: R_STEP detail, R_LOCK a lock. An empty step takes nothing. The release no longer toggles.
static int seq_edit_step(int kind, int id, int steps)
{
    const int step = seq_held_step(), track = seq_track();
    int done = 0;
    uint32_t f;
    if (step < 0)
        return 0;
    f = irq_save();
    if (track == SQ_DRUMS) {
        sq_hit_t *h = &pattern.drum[step][stepedit.lane & 7];
        if (h->velocity) {
            if (kind == R_STEP) {
                sd_hit_adjust(h, id, steps);
                done = 1;
            } else {
                done = sd_lock_set(h->lock, SQ_HIT_LOCKS, id, *drum_value(stepedit.lane & 7, id), steps, 0, 127, 4);
            }
        }
    } else {
        sq_step_t *x = &pattern.synth[track][step];
        if (x->count) {
            if (kind == R_STEP) {
                sd_step_adjust(x, id, steps);
                done = 1;
            } else {
                const param_t *pm = &PARAMS[id];
                uint8_t v[SP_COUNT];
                patch_values_locked(track, v);
                done = sd_lock_set(x->lock, SQ_LOCKS, id, v[id], steps, pm->min, pm->max, pm->step);
            }
        }
    }
    if (done) {
        stepedit.acted |= stepedit.held;
        pattern_touched();
    }
    irq_restore(f);
    return done;
}

// REC: a key played, or a knob turned, goes into the pattern. Pos and write in one stretch, so the tick cannot move between.
static struct { uint8_t live; int8_t track; uint8_t step; uint32_t t0; } rec_hold[27];   // the recorded note of each key down

static void rec_key(int key, int drum, int lane, int note)
{
    uint32_t f;
    if (!seqrec.armed || panel.page == PG_SEQ)
        return;
    f = irq_save();
    if (seq_running) {
        if (drum)
            sr_hit(&seqrec, &pattern, lane, player.pos[SQ_DRUMS] - 1, 100);
        else {
            const int step = sr_note(&seqrec, &pattern, selected, player.pos[selected] - 1, note, 100);
            if (step >= 0 && key >= 0 && key < 27) {
                rec_hold[key].live = 1;
                rec_hold[key].track = (int8_t)selected;
                rec_hold[key].step = (uint8_t)step;
                rec_hold[key].t0 = player.tick;
            }
        }
    } else if (drum) {
        sr_hit_step(&seqrec, &pattern, lane, 100);
    } else {
        sr_step_note(&seqrec, &pattern, selected, note);
    }
    pattern_touched();
    irq_restore(f);
}
// A key is let go: the note it recorded lasts as long as it was held
static void rec_release(int key)
{
    uint32_t f;
    if (key < 0 || key >= 27 || !rec_hold[key].live)
        return;
    rec_hold[key].live = 0;
    f = irq_save();
    if (seq_running && sr_length(&pattern, rec_hold[key].track, rec_hold[key].step, (int)(player.tick - rec_hold[key].t0)))
        pattern_touched();
    irq_restore(f);
}
static void rec_knob(int track, int id, int value)   // motion record: a lock on the step under the playhead
{
    uint32_t f;
    if (!seqrec.armed || !seq_running || panel.page == PG_SEQ)
        return;
    f = irq_save();
    if (sr_lock(&pattern, track, player.pos[track >= SQ_DRUMS ? SQ_DRUMS : track] - 1, id, value))
        pattern_touched();
    irq_restore(f);
}

// hold a step and press SEQ: its detail and locks go back to the defaults
static void seq_reset_step(void)
{
    const int step = seq_held_step(), track = seq_track();
    uint32_t f;
    if (step < 0)
        return;
    f = irq_save();
    if (track == SQ_DRUMS)
        sd_hit_reset(&pattern.drum[step][stepedit.lane & 7]);
    else
        sd_step_reset(&pattern.synth[track][step]);
    stepedit.acted |= stepedit.held;
    seq_release_locked(track);
    pattern_touched();
    irq_restore(f);
}

static const uint8_t PART_ORDER[6] = {MIDI_DRUMS, 0, 1, 2, 3, 4};   // as the screen lists them: DR P2 .. P6

static uint32_t part_place_of(int part)             // where the screen lists a part
{
    uint32_t i;
    for (i = 0; i < 5u && PART_ORDER[i] != part; i++)
        ;
    return i;
}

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
        view_char_at(x + 12u, y + 10u, (char)('0' + o), BLK, col, lcd_blit);
    }
}

static void kit_name(char out[12])
{
    const char *from = kit_count ? kit_ptr[drum_kit]->name : "NONE";
    int i;
    for (i = 0; i < 11 && from[i]; i++)
        out[i] = from[i];
    out[i] = 0;
}

#include "history.inc"

static const char *step_word(const step_t *s)
{
    static const char *const word[ST_COUNT] = {"KNOBS", "SOUND", "LOAD", "INIT", "CLEAR", "SAVE"};
    return s && s->kind < ST_COUNT ? word[s->kind] : "";
}

static void view_build(view_t *v)
{
    if (panel.page == PG_SAVE) {
        char held[12];
        int i = 0;
        held[0] = 0;
        if (panel.pat) {
            const char *from = "A PATTERN";
            if ((bankpat_used >> (panel.place & 15)) & 1u)
                for (; (held[i] = from[i]) != 0; i++)
                    ;
        } else if (panel.set) {
            if (set_used(panel.place % 8 + 1))
                for (const char *from = "A SET"; (held[i] = from[i]) != 0; i++)
                    ;
        } else if (selected != MIDI_DRUMS) {
            const soundlist_t list = sound_list(&bank, selected);
            if (panel.place < list.nuser && list.user[panel.place].used) {
                const char *from = list.names[list.user[panel.place].base];
                for (; i < 11 && from[i]; i++)
                    held[i] = from[i];
                held[i] = 0;
            }
        }
        view_menu(v, (int)part_place_of(selected), panel.pat ? 2 : panel.set, panel.action, panel.place, held,
                  (panel.pat ? bankpat_slot && bankpat_slot != panel.place + 1 && panel.action != AC_INIT
                             : panel.set && panel.action != AC_INIT
                      && (pending_blocks(&pending, panel.place + 1)           // another set waits, or this one is
                          || (panel.action == AC_LOAD && pending.slot == panel.place + 1))));   // not written yet
    } else if (panel.page == PG_SEQ) {
        const int track = seq_track(), length = pattern.length[track], pages = (length + 15) / 16 > 4 ? 4 : (length + 15) / 16;
        char note[5] = "";
        int held = -1, i;
        for (i = 0; i < 16 && held < 0; i++)
            if ((stepedit.held >> i) & 1u)
                held = i;
        if (held >= 0) {
            const int step = stepedit.page * 16 + held;
            if (track == SQ_DRUMS) {
                const char *word = pattern.drum[step][stepedit.lane & 7].velocity ? "ON" : "OFF";
                for (i = 0; word[i]; i++)
                    note[i] = word[i];
                note[i] = 0;
            } else if (pattern.synth[track][step].count) {
                view_note_name(pattern.synth[track][step].note[0], note);
            } else {
                note[0] = '-';
                note[1] = 0;
            }
            held = step;
        }
        view_seq(v, (int)part_place_of(selected), seq_running, (int)(tempo_bpm(&tempo) + 0.5f), stepedit.lane,
                 stepedit.page, pages < 1 ? 1 : pages, length, pattern.swing, note, held);
        view_seq_random(v, pattern.random);
        view_seq_rec(v, seqrec.mode, seqrec.armed ? (seq_running ? 1 : 2) : 0, seq_sync);
        if (held >= 0) {
            int id[SQ_LOCKS], val[SQ_LOCKS], n = 0, j;
            if (track == SQ_DRUMS) {
                const sq_hit_t *h = &pattern.drum[held][stepedit.lane & 7];
                for (j = 0; j < SQ_HIT_LOCKS; j++)
                    if (h->lock[j].id != SQ_NONE) {
                        id[n] = h->lock[j].id;
                        val[n++] = h->lock[j].value;
                    }
                view_seq_step(v, 1, h->velocity, 0, h->chance, h->ratchet, h->nudge, n, id, val);
            } else {
                const sq_step_t *x = &pattern.synth[track][held];
                for (j = 0; j < SQ_LOCKS; j++)
                    if (x->lock[j].id != SQ_NONE) {
                        id[n] = x->lock[j].id;
                        val[n++] = x->lock[j].value;
                    }
                view_seq_step(v, 0, x->velocity, x->length, x->chance, x->ratchet, x->nudge, n, id, val);
            }
        }
    } else if (panel_arp_page(panel.page)) {
        char held[16] = "";
        int i, at = 0;
        for (i = 0; i < arps[selected < SQ_SYNTHS ? selected : 0].nheld; i++) {
            char nm[5];
            int k = 0;
            view_note_name(arps[selected < SQ_SYNTHS ? selected : 0].held[i], nm);
            while (nm[k])
                k++;
            if (at + k + 1 > 15)
                break;
            if (at)
                held[at++] = ' ';
            for (k = 0; nm[k]; k++)
                held[at++] = nm[k];
            held[at] = 0;
        }
        view_arp(v, (int)part_place_of(selected), panel.page, &arps[selected < SQ_SYNTHS ? selected : 0].set, held);
    } else if (panel.page == PG_GLO) {
        view_glo(v, (int)part_place_of(selected), &scaling, (int)(tempo_bpm(&tempo) + 0.5f),
                 tempo_external(&tempo, audio_us), save_wait,
                 step_word(undo_peek(&history, 0)), step_word(undo_peek(&history, 1)));
    } else if (panel_fx_page(panel.page)) {
        uint8_t value[SP_COUNT] = {0};
        if (selected != MIDI_DRUMS)
            patch_values(selected, value);
        view_fx(v, (int)part_place_of(selected), panel.page, &value[SP_SEND_DELAY], fx_now, delay_playing,
                cores_started && !fm1_cpu1_on && !FX_REVERB_ON_ONE_CORE);
    } else if (selected == MIDI_DRUMS) {
        uint8_t value[4];
        char kit[12];
        int i;
        for (i = 0; i < 4; i++)
            value[i] = *drum_value(last_lane, drum_route(2u + (uint32_t)i, sel_shown));
        kit_name(kit);
        view_drums(v, value, (int)last_lane, kit, sel_shown);
    } else {
        uint8_t value[SP_COUNT];
        char name[21];
        browse_t b;
        uint32_t f = irq_save();
        b = browse[selected];
        irq_restore(f);
        patch_values(selected, value);
        const soundlist_t list = sound_list(&bank, selected);
        sounds_name(&b, &list, name);
        view_synth(v, selected, panel.page, value, name);
        if (oct.octave) {                            // the OCT buttons' shift, beside the parts
            char t[3] = {oct.octave > 0 ? '+' : '-', (char)('0' + (oct.octave > 0 ? oct.octave : -oct.octave)), 0};
            view_text(v, 0, 18, t);
        }
    }
    if (factory_shown > 0 && factory_shown < FR_GO)
        view_num(v, 7, view_text(v, 7, 0, "ERASE ALL SAVED IN "), factory_shown);
    else if (autosave_failed_until)
        view_text(v, 7, 0, "SAVE FAILED         ");
    else if (clear_note_until)
        view_text(v, 7, 0, "TRACK CLEARED       ");
    else if (pat_full_until)
        view_text(v, 7, 0, "PATTERN TOO FULL    ");
    else if (save_failed_until)
        view_text(v, 7, 0, "SOUND NOT SAVED     ");
    else if (undo_wait_until && panel.page == PG_GLO)
        view_text(v, 7, 0, "UNDO WAITS: SAVING  ");
    else if (bank_dirty || (pending.slot && !view_shown))
        view_text(v, 7, 0, save_wait ? "SAVING WHEN QUIET   " : "SAVING AFTER NOTES  ");
    else if (panel.page != PG_REVERB && cores_notice(cores_started, fm1_cpu1_on, fm1_cpu1_gave_up))
        view_text(v, 7, 0, cores_notice(cores_started, fm1_cpu1_on, fm1_cpu1_gave_up));
}

static int drawn_kind = -1;                         // what the screen holds: 0 a part, 1 slots, -1 anything
static int draw_at;                                 // the row the next step looks at first
static uint8_t clear_bands, slots_stale, whole_pending;

// Notes what the screen should show. The drawing happens in controls_draw_step, a piece each pass of the main loop,
// so that keys are read in between.
static void controls_draw(void)
{
    int kind = view_shown ? 1 : 0;
    if (kind != drawn_kind) {                       // another view
        drawn_kind = kind;
        if (kind) {
            clear_bands = 8;
        } else {
            view_forget(&shown_view);
            whole_pending = 1;
            draw_at = 0;
        }
    }
    if (kind)
        slots_stale = 1;
    else
        view_build(&want_view);
}

static void controls_draw_step(void)
{
    uint32_t from = fm1_ticks(), took;
    if (countdown_on || drawn_kind < 0)
        return;
    if (drawn_kind == 0) {
        if (!view_draw_step(&shown_view, &want_view, &draw_at, lcd_rect, lcd_blit) && whole_pending) {
            whole_pending = 0;
            dot_stale = 1;                          // the USB dot was painted over
        }
    } else if (clear_bands) {
        lcd_rect(0, (8u - clear_bands) * 30u, 240, 30, BG);
        if (!--clear_bands)
            dot_stale = 1;
    } else if (slots_stale) {
        slots_stale = 0;
        draw_slots(ms);
    }
    took = (fm1_ticks() - from) / FM1_TICKS_PER_US;
    if (took > draw_us_max)
        draw_us_max = took;
}

static void select_part(int part)
{
    uint32_t i;
    if (part == selected)
        return;
    for (i = 0; i < 27u; i++) {                      // keys still down belong to the old part: let them go
        int n = notemap_off(&key_map, (int)i);
        if (n >= 0)
            part_off(selected, n);
    }
    selected = part;
    if ((part == MIDI_DRUMS && panel.page != PG_SEQ) || panel.page == PG_SAVE)
        panel_home(&panel);
    stepedit.held = stepedit.acted = 0;               // what was held belonged to the other part
    seqrec.cursor = 0;
    se_page(&stepedit, 0, pattern.length[part == MIDI_DRUMS ? SQ_DRUMS : part]);   // and its page may not exist here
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
    state_t s, current;
    uint32_t p;
    if (!flash_ok || !set_content(slot, &s)) {       // what the set holds, also while its write still waits
        slot_flash(slot, RED, now);                  // nothing there
        return;
    }
    state_capture(&turn_was);
    for (p = 0; p < GB_PARTS; p++)                   // a changed sound waits at 00, whatever the slot brings
        part_stash((int)p);
    state_capture(&current);
    state_from_slot(&s, &current);
    select_part(s.selected);                         // releases keys held on the old part
    state_apply(&s);
    arps_apply(&s);
    pattern_load_set(slot);
    current_slot = (uint8_t)slot;
    state_changed = 1;
    step_if_changed(ST_LOAD);
    slot_flash(slot, GRN, now);
}

// HOME: a quick press = the home page (or cancel SAVE); kept down = the sets. Returns 1 if the screen needs drawing.
static int home_poll(uint32_t now)
{
    static uint32_t blink;
    int slot = -1, redraw = 0, shown;
    int down = (int)((fm1_in.buttons >> BT_HOME) & 1u);
    switch (home_step(&home, down, fm1_in.notes, now, &slot)) {
    case HOME_TAP:
        panel_home(&panel);
        redraw = 1;
        break;
    case HOME_LOAD:
        slot_load(slot + 1, now);
        redraw = 1;
        break;
    }
    {
        state_t s;
        int o = pending_take(&pending, save_held(music_on(), gb_fx_ringing(), save_wait), &s);
        if (o && pending.clear) {
            const int bad = state_erase(o);                  // the set's pattern slot stays: undo may bring the set back
            slot_flash(o, bad ? RED : GRN, ms);
            redraw = 1;
        } else if (o) {
            int pbad = 0;
            if (!pending.restore) {                          // the pattern first: a cut between the two leaves the old
                if (pending_patlen > 0)                      // sounds with the new pattern, and the set still loads
                    pbad = pattern_flash_write(PAT_SET1 + o - 1, pending_pat, pending_patlen);
                else if (pending_patclear)
                    pbad = pattern_flash_clear(PAT_SET1 + o - 1);
            }
            pending_patlen = 0;
            pending_patclear = 0;
            if (state_write(o, &s) || pbad) {
                slot_flash(o, RED, ms);
            } else {
                if (pending_makes_current(&pending)) {
                    current_slot = (uint8_t)o;
                    state_changed = 1;               // the autosave remembers the slot in use
                }
                slot_flash(o, GRN, ms);
            }
            redraw = 1;
        }
    }
    if (bankpat_slot && !save_held(music_on(), gb_fx_ringing(), save_wait)) {
        const int place = bankpat_slot - 1;
        const int rc = bankpat_clear ? pattern_flash_clear(PAT_BANK1 + place)
                                     : pattern_flash_write(PAT_BANK1 + place, bankpat_buf, bankpat_len);
        bankpat_slot = 0;
        if (rc) {
            bankpat_used = (uint16_t)(bankpat_clear ? bankpat_used | (1u << place) : bankpat_used & ~(1u << place));
            save_failed_until = now + NOTE_MS;
        }
        redraw = 1;
    }
    if (flash_slot && (int32_t)(now - flash_until) >= 0) {
        flash_slot = 0;
        redraw = 1;
    }
    if (pending.slot && (now >> 7) != blink) {
        blink = now >> 7;
        redraw = 1;
    }
    // a save waiting for notes shows the sets; one waiting only for the effects leaves the page, so that the
    // feedback it waits for can be turned down
    shown = slots_visible(home_showing(&home, now), music_on() ? pending.slot : 0, flash_slot);
    if (shown != view_shown) {
        view_shown = shown;
        redraw = 1;
    }
    return redraw;
}

// With EDIT held a black key does what its label says. Returns 1 if the screen changed.
static int edit_function(int key, uint32_t now)
{
    int e = edit_key(key);
    if (e >= EK_DRUMS && e <= EK_PART6) {
        int before = selected;
        select_part(PART_ORDER[e - EK_DRUMS]);
        if (selected != before)
            state_changed = 1;
    } else if (e == EK_PITCH) {
        panel_pitch(&panel, selected == MIDI_DRUMS);
    } else if ((e == EK_MONO || e == EK_POLY) && selected == 2) {
        int fresh = turn_begin(ST_KNOBS, now);
        patch_change(2, SP_MONO, e == EK_MONO);
        turn_done(ST_KNOBS, fresh, now);
    } else {
        return 0;
    }
    return 1;
}

// where SAVE offers to put a set: the one in use, else the first empty one
static int set_place(void)
{
    int i;
    if (current_slot)
        return current_slot - 1;
    for (i = 1; i < STORE_OBJECTS; i++)
        if (!slot_used[i])
            return i - 1;
    return 0;
}
static void save_place_default(void)
{
    if (panel.pat) {                                 // the first empty bank place, else the first
        int i;
        panel.place = 0;
        for (i = 15; i >= 0; i--)
            if (!((bankpat_used >> i) & 1u))
                panel.place = (int8_t)i;
    } else if (panel.set) {
        panel.place = (int8_t)set_place();
    } else if (selected != MIDI_DRUMS) {             // the drums have no sound places
        const soundlist_t list = sound_list(&bank, selected);
        panel.place = (int8_t)save_place(&browse[selected], &list);
    }
}

// The menu's action on a set. 1 = done; 0 = nothing to do, or another set is still to be written.
static int set_action(int action, int slot, uint32_t now)
{
    state_t s, current;
    uint32_t p;
    if (action == AC_INIT) {
        state_capture(&turn_was);
        for (p = 0; p < GB_PARTS; p++)               // a changed sound waits at 00
            part_stash((int)p);
        state_capture(&current);
        state_init(&s, &current, &bank);
        state_apply(&s);
        arps_apply(&s);
        pattern_load_packed(0, 0);
        current_slot = 0;
        step_if_changed(ST_INIT);
    } else if (pending_blocks(&pending, slot) || (action != AC_SAVE && !set_used(slot))) {
        return 0;
    } else if (action == AC_LOAD) {
        if (pending.slot == slot)
            return 0;                                // not written yet
        slot_load(slot, now);
        return 1;
    } else if (action == AC_CLEAR) {
        step_take(ST_CLEAR, 2, 0, slot);
        pending_clear_request(&pending, slot);
        pending_patlen = 0;
        pending_patclear = 0;
        if (current_slot == slot)
            current_slot = 0;
    } else {
        step_take(ST_SAVE, 2, 0, slot);
        const int n = pp_pack(&pattern, pat_buf, PP_MAX);   // packed apart: a waiting snapshot is never half overwritten
        state_capture(&s);                           // as it is now; written when nothing sounds
        pending_request(&pending, slot, &s);
        pending_patlen = 0;
        pending_patclear = 0;
        if (n > 0) {
            int i;
            for (i = 0; i < n; i++)
                pending_pat[i] = pat_buf[i];
            pending_patlen = n;
        } else {
            pending_patclear = 1;                    // no pattern to keep: the set's old one must not stay under new sounds
            pat_full_until = ms + 1500u;             // the sounds are saved, the pattern too full to go with them
        }
        return 1;
    }
    state_changed = 1;
    return 1;
}

// The menu's action on a bank place (0..15). 1 = done, 0 = nothing to do, or another bank write is still waiting.
// SAVE keeps the pattern as it is now and writes it when nothing sounds.
static int bank_action(int action, int place)
{
    const int used = (bankpat_used >> place) & 1;
    if (action == AC_INIT) {
        pattern_load_packed(0, 0);
        return 1;
    }
    if (bankpat_slot && bankpat_slot != place + 1)
        return 0;                                    // another place is still being written
    if (action == AC_SAVE) {
        int i;
        const int n = pp_pack(&pattern, pat_buf, PP_MAX);
        if (n < 0) {
            pat_full_until = ms + 1500u;             // too full to keep: nothing changes
            return 0;
        }
        for (i = 0; i < n; i++)
            bankpat_buf[i] = pat_buf[i];
        bankpat_len = n;
        bankpat_slot = (uint8_t)(place + 1);
        bankpat_clear = 0;
        bankpat_used |= (uint16_t)(1u << place);
        return 1;
    }
    if (!used)
        return 0;
    if (action == AC_LOAD) {
        if (bankpat_slot == place + 1 && !bankpat_clear) {
            pattern_load_packed(bankpat_buf, bankpat_len);        // not written yet: what it will hold
            return 1;
        }
        {
            const int n = flash_ok ? pat_read(&st_io, PAT_BANK1 + place, pat_buf, (int)sizeof pat_buf) : 0;
            return n > 0 && pattern_load_packed(pat_buf, n);
        }
    }
    bankpat_slot = (uint8_t)(place + 1);             // CLEAR
    bankpat_clear = 1;
    bankpat_used &= (uint16_t)~(1u << place);
    return 1;
}

// the same for the selected part's sound, or the drums' settings
static int sound_action(int action, int place)
{
    state_t s;
    uint32_t i;
    if (selected == MIDI_DRUMS) {                    // INIT only: the lanes and the drum effect sends
        state_capture(&turn_was);
        state_capture(&s);
        state_init_drums(&s);
        drums_apply(&s);
        for (i = FX_DRUM_REVERB; i <= FX_DRUM_CHORUS; i++)
            fx_now[i] = s.fx[i];
        fx_apply();
        if (!step_if_changed(ST_INIT))
            return 0;
        state_changed = 1;
        return 1;
    }
    {
        const soundlist_t list = sound_list(&bank, selected);
        if (action == AC_INIT) {
            state_capture(&turn_was);
            part_goto_sound(selected, &bank, 1);
            if (!step_if_changed(ST_INIT))
                return 0;                            // it is there already
        } else if (action == AC_SAVE) {
            step_take(ST_SAVE, 1, selected, place);
            part_save_sound(selected, &bank, place);
            bank_dirty = 1;
        } else if (!list.user[place].used) {
            return 0;
        } else if (action == AC_LOAD) {
            state_capture(&turn_was);
            part_goto_sound(selected, &bank, list.nfactory + 1 + place);
            if (!step_if_changed(ST_LOAD))
                return 0;                            // already playing it
        } else {
            step_take(ST_CLEAR, 1, selected, place);
            sounds_clear(&list, place);
            parts_cleared(&bank, selected, place);
            bank_dirty = 1;
        }
    }
    state_changed = 1;
    return 1;
}

static int button_pressed(int button, uint32_t now)
{
    int r;
    if (button == BT_SEQ && panel.page == PG_SEQ && seq_held_step() >= 0) {
        seq_reset_step();                            // a step is held: SEQ resets it, the view stays
        return 1;
    }
    if (button == BT_PLAY && ((fm1_in.buttons >> BT_EDIT) & 1u)) {
        uint32_t f;                                  // EDIT + PLAY: CLEAR, this track's steps (all drum lanes); undoable
        pattern_keep_for_undo();
        f = irq_save();
        sr_clear_track(&pattern, seq_track());
        seq_release_locked(seq_track());
        stepedit.held = stepedit.acted = 0;
        pattern_touched();
        irq_restore(f);
        clear_note_until = now + NOTE_MS;
        return 1;
    }
    if (button == BT_REC && ((fm1_in.buttons >> BT_EDIT) & 1u)) {
        uint32_t f;                                  // EDIT + REC: QUANTIZE, this track's notes back on the grid
        pattern_keep_for_undo();
        f = irq_save();
        if (sr_quantize(&pattern, seq_track()))
            pattern_touched();
        irq_restore(f);
        return 1;
    }
    if (button == BT_SEQ && ((fm1_in.buttons >> BT_EDIT) & 1u)) {
        pattern_undo();                              // EDIT + SEQ: the pattern before the last load, init or clear; again: redo
        return 1;
    }
    r = panel_press(&panel, button, selected == MIDI_DRUMS);
    if (r == PA_OPEN_SAVE) {
        save_place_default();
    } else if (r == PA_DO) {
        int done = panel.pat ? bank_action(panel.action, panel.place)
                             : panel.set ? set_action(panel.action, panel.place + 1, now) : sound_action(panel.action, panel.place);
        if (!done)
            panel.page = PG_SAVE;                    // nothing happened: the menu stays
    } else if (r == PA_PLAY) {
        seq_request = seq_running ? 2 : 1;           // the audio interrupt starts or stops it
    } else if (r == PA_REC) {
        seqrec.armed = !seqrec.armed;
        seqrec.cursor = 0;
    } else if (r == PA_REST) {
        uint32_t f = irq_save();
        sr_rest(&seqrec, &pattern, seq_track());
        irq_restore(f);
    } else if (r == PA_UNDO || r == PA_REDO) {
        if (history_move(r == PA_REDO) < 0)
            undo_wait_until = now + NOTE_MS;
    }
    return r != PA_NONE;
}

static int turn_apply(int encoder, int steps, int sel)
{
    int drums = selected == MIDI_DRUMS;
    route_t r;
    panel.held = stepedit.held != 0;
    r = panel_route(&panel, encoder, drums, sel);
    int dir = steps > 0 ? 1 : -1, n;
    switch (r.kind) {
    case R_PARAM: {
        const int v = param_apply(r.id, *patch_field(selected, r.id), steps);
        patch_change(selected, r.id, v);
        rec_knob(selected, r.id, v);
        break;
    }
    case R_PAGE:
        panel_turn_page(&panel, dir);
        break;
    case R_SOUND:
        for (n = steps * dir; n; n--)
            part_turn_sound(selected, &bank, dir);
        break;
    case R_KIT:
        kit_select((int)drum_kit + dir);
        break;
    case R_DRUM:
        drum_change(last_lane, r.id, knob_apply(*drum_value(last_lane, r.id), steps));
        rec_knob(SQ_DRUMS + (int)last_lane, r.id, *drum_value(last_lane, r.id));
        break;
    case R_PLACE:
        if (!panel.set && !panel.pat && drums)
            return 0;
        panel_turn_place(&panel, steps, panel.pat ? 16 : panel.set ? STORE_OBJECTS - 1 : sound_list(&bank, selected).nuser);
        break;
    case R_ACTION:
        if (!panel_turn_action(&panel, dir, drums))
            return 0;
        break;
    case R_SEQ: {                                    // the step view: length of this lane, swing of the pattern
        uint32_t f = irq_save();
        if (r.id == SQK_LENGTH) {
            int len = pattern.length[seq_track()] + steps;
            pattern.length[seq_track()] = (uint8_t)(len < 1 ? 1 : len > SQ_STEPS ? SQ_STEPS : len);
            se_page(&stepedit, 0, pattern.length[seq_track()]);
            seq_release_locked(seq_track());
            pattern_touched();
        } else {
            int sw = pattern.swing + steps;
            pattern.swing = (uint8_t)(sw < 50 ? 50 : sw > 75 ? 75 : sw);
            pattern_touched();
        }
        irq_restore(f);
        break;
    }
    case R_STEP:
    case R_LOCK:
        return seq_edit_step(r.kind, r.id, steps);
    case R_ARP:                                      // the arpeggiator of the selected part
        if (selected != MIDI_DRUMS) {
            uint32_t f = irq_save();
            arp_set_t *s = &arps[selected];
            if (arp_turn(s, r.id, steps)) {
                if ((r.id == ARP_MODE && s->mode == AM_OFF) || (r.id == ARP_LATCH && !s->latch))
                    arp_part_off(selected);          // switched off, or let go of what was latched: the notes end (a change
                                                     // of mode or chord while it plays just goes on from the next step)
                state_changed = 1;
            }
            irq_restore(f);
        }
        break;
    case R_SYNC:
        seq_sync = (uint8_t)(seq_sync + dir < 0 ? 0 : seq_sync + dir > SYNC_START ? SYNC_START : seq_sync + dir);
        state_changed = 1;
        break;
    case R_SEQRAND: {                                // randomise, 0 to 100 by 5
        uint32_t f = irq_save();
        const int v = pattern.random + steps * 5;
        pattern.random = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        pattern_touched();
        irq_restore(f);
        break;
    }
    case R_SEQPAGE:                                  // SELECT in the step view
        se_page(&stepedit, dir, seq_length());
        break;
    case R_RECMODE:
        if (sr_mode_turn(&seqrec, dir))
            state_changed = 1;
        break;
    case R_KIND:
        if (panel_turn_kind(&panel, dir, drums))
            save_place_default();
        break;
    case R_SHAPE:
        if (selected >= 3)                           // parts 5 and 6 are what they are
            return 0;
        patch_change(selected, SP_SHAPE, param_apply(SP_SHAPE, *patch_field(selected, SP_SHAPE), dir));
        break;
    case R_FX:
        n = r.id == FX_TIME ? fx_now[r.id] + steps : knob_apply(fx_now[r.id], steps);
        n = n < 0 ? 0 : n > FX_MAX[r.id] ? FX_MAX[r.id] : n;
        if (n == fx_now[r.id])
            return 0;
        fx_now[r.id] = (uint8_t)n;
        fx_apply();
        state_changed = 1;
        break;
    case R_GLOBAL:
        if (r.id == GL_WAIT) {
            if (save_wait == (dir > 0))
                return 0;
            save_wait = dir > 0;
        } else if (r.id == GL_BPM) {
            uint32_t f = irq_save();
            int before = tempo.manual;
            tempo_knob(&tempo, steps, audio_us);
            n = tempo.manual != before;
            irq_restore(f);
            if (!n)
                return 0;
        } else if (r.id == GL_KEY)
            scaling.key = (uint8_t)((scaling.key + 12 + dir) % 12);
        else if (r.id == GL_SCALE)
            scaling.scale = (uint8_t)(dir > 0 ? (scaling.scale < SCALE_COUNT - 1 ? scaling.scale + 1 : scaling.scale)
                                              : (scaling.scale ? scaling.scale - 1 : 0));
        else
            scaling.mode = dir > 0 ? SCALE_FOLD : SCALE_SNAP;
        state_changed = 1;
        break;
    default:
        return 0;
    }
    return 1;
}

// a turn that changes the setup belongs to a step of undo
static int knob_turned(int encoder, int steps, int sel, uint32_t now)
{
    route_t r;
    int kind, fresh, drawn;
    panel.held = stepedit.held != 0;
    r = panel_route(&panel, encoder, selected == MIDI_DRUMS, sel);
    kind = r.kind == R_SOUND ? ST_SOUND : ST_KNOBS;
    if (r.kind == R_NONE || r.kind == R_PAGE || r.kind == R_PLACE || r.kind == R_KIND || r.kind == R_ACTION
        || r.kind == R_SEQ || r.kind == R_STEP || r.kind == R_LOCK || r.kind == R_RECMODE || r.kind == R_SYNC || r.kind == R_SEQPAGE || r.kind == R_SEQRAND || r.kind == R_ARP)   // the pattern has no undo yet
        return turn_apply(encoder, steps, sel);
    fresh = turn_begin(kind, now);
    drawn = turn_apply(encoder, steps, sel);
    turn_done(kind, fresh, now);
    return drawn;
}

static void controls_init(void) { notemap_reset(&key_map); }

// The lights follow the panel (leds.h). The scan in TIMER5 shows fm1_led (lit) and fm1_led_dim (the glow), one bit a
// light in the columns and rows of FM1_KEYMAP.
static void leds_poll(void)
{
    static leds_t shown;
    led_in_t in;
    leds_t now;
    uint32_t col, row;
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
    in.rec = seqrec.armed ? (uint8_t)(seq_running ? 1 : 2) : 0;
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
    leds_work(&in, &now);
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

static void controls_poll(uint32_t now)
{
    uint32_t i, released, pressed = keys_changed(&keys, fm1_in.notes, &released);
    uint32_t buttons = fm1_in.buttons, hit = buttons & ~buttons_was;
    int sel = (int)((buttons >> BT_SEL) & 1u), changed = 0, w;
    buttons_was = buttons;

    if (sel != sel_shown) {
        sel_shown = sel;
        if (selected == MIDI_DRUMS)
            changed = 1;
    }
    for (i = 0; i < 27u; i++)                        // releases first: they belong to the part that started them
        if (released & (1u << i)) {
            int n = notemap_off(&key_map, (int)i);
            if (n >= 0)
                part_off(selected, n);
            rec_release((int)i);
            if (panel.page == PG_SEQ)
                seq_key(0, (int)i, 0);               // the step view: a key let go
        }
    if (buttons & (1u << BT_HOME)) {
        if (pressed)
            stepedit.acted |= stepedit.held;         // a key used for something else: the held step is not a tap
        pressed = 0;                                 // with HOME held the keys choose slots, they do not play
    } else if (buttons & (1u << BT_EDIT)) {
        if (pressed)
            stepedit.acted |= stepedit.held;
        for (i = 0; i < 27u; i++)
            if (pressed & (1u << i))
                changed |= edit_function((int)i, now);
        pressed = 0;
    }
    for (i = 0; i < 27u; i++) {
        if (!(pressed & (1u << i)))
            continue;
        if (panel.page == PG_SEQ) {                  // the step view: the white keys are the steps
            seq_key(1, (int)i, scale_key(&scaling, (int)i, oct.octave));
            changed = 1;
        } else if (selected == MIDI_DRUMS) {
            int lane = slot_of_key((int)i);
            if (lane >= 0) {
                uint32_t f = irq_save();
                gb_drum_hit(lane, 100);
                irq_restore(f);
                rec_key((int)i, 1, lane, 0);
                last_lane = (uint32_t)lane;
                changed = 1;
            }
        } else {
            int n = notemap_on(&key_map, (int)i, scale_key(&scaling, (int)i, oct.octave));
            if (n >= 0) {                            // FOLD: a black key plays nothing
                part_on(selected, n, 100);
                rec_key((int)i, 0, 0, n);
            }
        }
    }
    if (oct_step(&oct, (int)((buttons >> BT_OCT_DOWN) & 1u), (int)((buttons >> BT_OCT_UP) & 1u))) {
        changed = 1;
    }
    if (buttons & (1u << BT_HOME)) {
        changed |= panel_home_held(&panel);          // HOME cancels SAVE, however long it is held
        hit &= ~(1u << BT_SAVE);                     // and SAVE does nothing meanwhile
    }
    for (w = BT_FX; w <= BT_REC; w++)
        if ((hit & (1u << w)) && w != BT_HOME)
            changed |= button_pressed(w, now);
    for (i = 0; i < FM1_NENC; i++) {
        int32_t s = fm1_enc_take(i);
        if (s)
            changed |= knob_turned((int)i, (int)s, sel, now);
    }
    if (home_poll(now))
        changed = 1;
    {
        static uint8_t waiting;
        int r = bank_write();
        if (r < 0) {
            save_failed_until = now + NOTE_MS;
            changed = 1;
        }
        if (waiting != bank_dirty) {
            waiting = bank_dirty;
            changed = 1;
        }
        if (autosave_failed_until && (int32_t)(now - autosave_failed_until) >= 0) {
            autosave_failed_until = 0;
            changed = 1;
        }
        if (clear_note_until && (int32_t)(now - clear_note_until) >= 0) {
            clear_note_until = 0;
            changed = 1;
        }
        if (pat_full_until && (int32_t)(now - pat_full_until) >= 0) {
            pat_full_until = 0;
            changed = 1;
        }
        if (save_failed_until && (int32_t)(now - save_failed_until) >= 0) {
            save_failed_until = 0;
            changed = 1;
        }
        if (undo_wait_until && (int32_t)(now - undo_wait_until) >= 0) {
            undo_wait_until = 0;
            changed = 1;
        }
    }
    {                                                // what the clock changes on the GLO and delay pages
        static uint16_t was;
        uint16_t is = (uint16_t)((int)(tempo_bpm(&tempo) + 0.5f) | (tempo_external(&tempo, audio_us) << 10)
                                 | (delay_playing << 11) | (seq_running << 15));
        if (is != was) {
            was = is;
            if (panel.page == PG_GLO || panel.page == PG_DELAY || panel.page == PG_SEQ)
                changed = 1;
        }
    }
    panel.rec_step = seqrec.armed && !seq_running;
    {
        static uint8_t was_running;
        if (was_running && !seq_running)
            seqrec.cursor = 0;                       // a stop puts step record's cursor back
        was_running = seq_running;
    }
    if (panel.page != PG_SEQ)
        stepedit.held = stepedit.acted = 0;          // leaving the view lets go of what was held
    if (changed || screen_dirty) {                   // screen_dirty: MIDI changed the sound on show
        screen_dirty = 0;
        controls_draw();
    }
    controls_draw_step();
    leds_poll();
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
