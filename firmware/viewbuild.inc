// SPDX-License-Identifier: GPL-3.0-or-later
// What the screen shows: the part list, slots, view_build for every page, and the drawing in small steps.
// Part of controls.inc (included from it, in main.c's single translation unit).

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

// the line under the knobs while the custom kit plays: where the lane's sound comes from, "SRC CLUB KICK"
static void custom_src_text(uint32_t lane, char out[21])
{
    const uint32_t k = custom_map[lane & 7u][0];
    const char *kit = k < kit_count ? kit_ptr[k]->name : "(GONE)", *ln = view_lane_name(custom_map[lane & 7u][1]);
    int n = 0, i;
    out[0] = 0;
    if (drum_kit != KIT_CUSTOM)
        return;
    for (i = 0; "SRC "[i]; i++)
        out[n++] = "SRC "[i];
    for (i = 0; kit[i] && n < 12; i++)
        out[n++] = kit[i];
    out[n++] = ' ';
    for (i = 0; ln[i] && n < 20; i++)
        out[n++] = ln[i];
    out[n] = 0;
}

static void kit_name(char out[12])
{
    const char *from = !kit_count ? "NONE" : drum_kit == KIT_CUSTOM ? "CUSTOM" : kit_ptr[drum_kit]->name;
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
        if (panel.what == WHAT_PATTERN) {
            const char *from = "A PATTERN";
            if ((bankpat_used >> (panel.place & 15)) & 1u)
                for (; (held[i] = from[i]) != 0; i++)
                    ;
        } else if (panel.what == WHAT_SET) {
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
        view_menu(v, (int)part_place_of(selected), panel.what, panel.action, panel.place, held,
                  menu_blocked(panel.what, panel.action, panel.place, pending.slot, bankpat_slot));
    } else if (panel.page == PG_SONG) {
        view_song(v, &song, song_cur, song_run ? songp.idx : -1);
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
        view_seq_random(v, pattern.random, countin_bars);
        view_seq_rec(v, seqrec.mode, seqrec.armed ? (seq_running || ci.on ? 1 : 2) : 0, seq_sync);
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
        char src[21];
        custom_src_text(last_lane, src);
        view_drums(v, value, (int)last_lane, kit, sel_shown, src);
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
    else if (ci.on)
        view_count_in(v, ci_beats_left((const countin_t *)&ci));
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
    int kind = view_shown && factory_shown <= 0 ? 1 : 0;      // the reset count is a line of the normal view, not of the sets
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
