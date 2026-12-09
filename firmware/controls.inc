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

#include "seqedit.inc"
#include "viewbuild.inc"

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

#include "savemenu.inc"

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

// The demo song: the chain of demosong.h, its tempo, the BALSAS-made 8BIT kit if there is one, and a few settings for the
// bass, the lead and the chords (one undo step). Called on the song page with an empty chain.
static void song_load_demo(uint32_t now)
{
    uint32_t f;
    unsigned k, i;
    int fresh = turn_begin(ST_KNOBS, now);
    patch_change(0, SP_CUTOFF, 70);
    patch_change(0, SP_RESONANCE, 45);
    patch_change(0, SP_DECAY, 50);
    patch_change(0, SP_SUSTAIN, 60);
    patch_change(1, SP_CUTOFF, 104);
    patch_change(1, SP_DECAY, 40);
    patch_change(1, SP_SUSTAIN, 30);
    patch_change(1, SP_SEND_DELAY, 40);
    patch_change(2, SP_CUTOFF, 84);
    patch_change(2, SP_DECAY, 45);
    patch_change(2, SP_SUSTAIN, 20);
    turn_done(ST_KNOBS, fresh, now);
    for (k = 0; k < kit_count; k++) {                // the kit named 8BIT, when it is among them
        const char *n = kit_ptr[k]->name;
        if (n[0] == '8' && n[1] == 'B' && n[2] == 'I' && n[3] == 'T' && !n[4])
            kit_select((int)k);
    }
    f = irq_save();
    tempo_set(&tempo, DEMO_TEMPO);
    song_defaults(&song);
    for (i = 0; i < DEMO_CHAIN_LEN; i++) {
        song.e[i][0] = (uint8_t)(SONG_BANK + DEMO_CHAIN[i][0]);
        song.e[i][1] = DEMO_CHAIN[i][1];
    }
    song.len = DEMO_CHAIN_LEN;
    song.on = 1;
    song_cur = 0;
    next_ready = 0;
    irq_restore(f);
    state_changed = 1;
}

// The dubstep demo: pattern D5 alone in the chain, 140 BPM, the CLUB kit when there is one, and settings for a sub, a folded
// wobble and a stab (one undo step). Called on the song page with an empty chain.
static void song_load_dub(uint32_t now)
{
    uint32_t f;
    unsigned k;
    int fresh = turn_begin(ST_KNOBS, now);
    patch_change(0, SP_CUTOFF, 44);
    patch_change(0, SP_RESONANCE, 16);
    patch_change(0, SP_SUSTAIN, 127);
    patch_change(0, SP_DECAY, 127);
    patch_change(1, SP_SHAPE, 2);
    patch_change(1, SP_RESONANCE, 78);
    patch_change(1, SP_ATTACK, 0);
    patch_change(1, SP_SUSTAIN, 120);
    patch_change(1, SP_RELEASE, 24);
    patch_change(1, SP_SEND_DELAY, 28);
    patch_change(1, SP_SEND_REVERB, 18);
    patch_change(2, SP_CUTOFF, 70);
    patch_change(2, SP_RESONANCE, 30);
    patch_change(2, SP_ATTACK, 0);
    patch_change(2, SP_DECAY, 40);
    patch_change(2, SP_SUSTAIN, 10);
    patch_change(2, SP_SEND_DELAY, 45);
    patch_change(2, SP_SEND_REVERB, 55);
    turn_done(ST_KNOBS, fresh, now);
    for (k = 0; k < kit_count; k++) {
        const char *n = kit_ptr[k]->name;
        if (n[0] == 'C' && n[1] == 'L' && n[2] == 'U' && n[3] == 'B' && !n[4])
            kit_select((int)k);
    }
    f = irq_save();
    tempo_set(&tempo, DEMO_DUB_TEMPO);
    song_defaults(&song);
    song.e[0][0] = (uint8_t)(SONG_BANK + DEMO_PATTERNS);
    song.e[0][1] = 1;
    song.len = 1;
    song.on = 1;
    song_cur = 0;
    next_ready = 0;
    irq_restore(f);
    state_changed = 1;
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
    if (button == BT_SEQ && ((fm1_in.buttons >> BT_SEL) & 1u)) {
        panel.page = (uint8_t)(panel.page == PG_SONG ? PG_HOME : PG_SONG);   // SEL + SEQ: the song page
        panel.held = 0;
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
        int done = panel.what == WHAT_PATTERN ? bank_action(panel.action, panel.place)
                             : panel.what == WHAT_SET ? set_action(panel.action, panel.place + 1, now) : sound_action(panel.action, panel.place);
        if (!done)
            panel.page = PG_SAVE;                    // nothing happened: the menu stays
    } else if (r == PA_PLAY) {
        seq_request = (seq_running || ci.on) ? 2 : seqrec.armed ? 4 : 1;   // the audio interrupt starts or stops it; recording counts in first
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
    case R_KIT: {
        int lane = -1, i;
        for (i = 0; i < 27 && lane < 0; i++)         // a lane key held: PRESETS picks that lane's sound (the custom kit)
            if (((fm1_in.notes >> i) & 1u) && slot_of_key(i) >= 0)
                lane = slot_of_key(i);
        if (lane >= 0) {
            last_lane = (uint32_t)lane;
            if (!custom_edit(lane, dir))
                return 0;
        } else {
            kit_select(kit_pos() + dir);
        }
        break;
    }
    case R_DRUM:
        drum_change(last_lane, r.id, knob_apply(*drum_value(last_lane, r.id), steps));
        rec_knob(SQ_DRUMS + (int)last_lane, r.id, *drum_value(last_lane, r.id));
        break;
    case R_PLACE:
        if (panel.what == WHAT_SOUND && drums)
            return 0;
        panel_turn_place(&panel, steps, panel.what == WHAT_PATTERN ? 16 : panel.what == WHAT_SET ? STORE_OBJECTS - 1 : sound_list(&bank, selected).nuser);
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
            arp_set_t *s = &arps[selected].set;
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
    case R_SONGCUR: {                                // the cursor: the entries, and the place after the last
        const int top = song.len < SONG_MAX ? song.len : SONG_MAX - 1, v = song_cur + dir;
        if (v < 0 || v > top)
            return 0;
        song_cur = (uint8_t)v;
        break;
    }
    case R_SONGPAT:
    case R_SONGREP:
    case R_SONGINS:
    case R_SONGON: {
        uint32_t f = irq_save();
        int ok = 0, demo_now = 0;
        if (r.kind == R_SONGPAT)
            ok = song_turn_slot(&song, song_cur, dir);
        else if (r.kind == R_SONGREP)
            ok = song_turn_reps(&song, song_cur, dir);
        else if (r.kind == R_SONGINS && dir > 0 && song.len == 0)
            demo_now = 1;                            // an empty chain: K3 right brings the demo song
        else if (r.kind == R_SONGINS && dir < 0 && song.len == 0)
            demo_now = 2;                            // ... and K3 left the dubstep one
        else if (r.kind == R_SONGINS)
            ok = dir > 0 ? song_insert(&song, song_cur) : song_delete(&song, song_cur);
        else if (song.on != (dir > 0)) {
            song.on = (uint8_t)(dir > 0);
            ok = 1;
        }
        if (song_cur > (song.len < SONG_MAX ? song.len : SONG_MAX - 1))
            song_cur = (uint8_t)(song.len < SONG_MAX ? song.len : SONG_MAX - 1);
        next_ready = 0;                              // an edit: what was brought ahead may no longer be the next one
        irq_restore(f);
        if (demo_now) {
            if (demo_now == 2)
                song_load_dub(ms);
            else
                song_load_demo(ms);
            break;
        }
        if (!ok)
            return 0;
        state_changed = 1;
        break;
    }
    case R_COUNTIN:                                  // OFF, 1 BAR, 2 BARS; no wrap at the ends
    {
        const int v = (int)countin_bars + dir;
        if (v >= 0 && v <= CI_MAX_BARS && v != countin_bars) {
            countin_bars = (uint8_t)v;
            state_changed = 1;
        }
        break;
    }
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
        || r.kind == R_SEQ || r.kind == R_STEP || r.kind == R_LOCK || r.kind == R_RECMODE || r.kind == R_SYNC || r.kind == R_SEQPAGE || r.kind == R_SEQRAND || r.kind == R_COUNTIN || r.kind == R_ARP || (r.kind >= R_SONGCUR && r.kind <= R_SONGON))   // the pattern has no undo yet
        return turn_apply(encoder, steps, sel);
    fresh = turn_begin(kind, now);
    drawn = turn_apply(encoder, steps, sel);
    turn_done(kind, fresh, now);
    return drawn;
}

static void controls_init(void) { notemap_reset(&key_map); }

#include "leds.inc"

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
        if (panel.page == PG_SONG) {                 // the song page: a white key jumps to that entry
            const int e = se_step_of_key((int)i);
            if (e >= 0 && e <= (song.len < SONG_MAX ? song.len : SONG_MAX - 1)) {
                song_cur = (uint8_t)e;
                changed = 1;
            }
        } else if (panel.page == PG_SEQ) {           // the step view: the white keys are the steps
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
    if (song_service(now))
        changed = 1;
    panel.rec_step = seqrec.armed && !seq_running && !ci.on;
    {
        static uint8_t was_beats;
        const uint8_t beats = (uint8_t)ci_beats_left((const countin_t *)&ci);
        if (beats != was_beats) {
            was_beats = beats;                       // the count on screen
            changed = 1;
        }
    }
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
