// SPDX-License-Identifier: GPL-3.0-or-later
// The scenarios: each runs in a process of its own (the helpers are in helpers.inc).
#include "helpers.inc"

// ------------------------------------------------------------------------------------------------ scenarios

static void sc_boot_on_blank_flash_gives_defaults(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    CHECK(selected == 2);
    CHECK(h_flash_ops == 0);
    for (int o = 1; o < STORE_OBJECTS; o++) CHECK(!slot_used[o]);
    h_poll(5000);
    CHECK(h_flash_ops == 0);                      // nothing changed: nothing written
    h_clean();
}

static void sc_autosave_after_a_knob_turn_writes_when_quiet_and_survives_power_off(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_turn(EN_K1, 3);                         // home page, K1: cutoff, 4 a click
        CHECK(patches[2].cutoff == 90 + 12);
        h_poll(2000);
        CHECK(h_flash_ops == 0);                  // not yet: 3 s of peace first
        h_poll(2500);
        CHECK(h_flash_ops > 0 && saves > 0);
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    CHECK(patches[2].cutoff == 102);
    h_clean();
}

static void sc_nothing_is_written_while_a_key_is_held_or_the_sequencer_runs(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    h_key(7, 1);                                  // a note sounds
    h_turn(EN_K1, 2);
    h_poll(8000);
    CHECK(h_flash_ops == 0);
    h_key(7, 0);
    h_poll(5000);                                 // released; the voice rings out; then the write
    CHECK(h_flash_ops > 0);
    h_flash_ops = 0;
    h_press(BT_PLAY);                             // the sequencer runs
    CHECK(seq_running);
    h_turn(EN_K1, 2);
    h_poll(8000);
    CHECK(h_flash_ops == 0);
    h_press(BT_PLAY);
    h_poll(5000);
    CHECK(!seq_running && h_flash_ops > 0);
    h_clean();
}

static void sc_a_set_saved_comes_back_after_power_off(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_turn(EN_K1, 5);                         // a sound change worth keeping: cutoff 110
        h_press(BT_SAVE);                         // the SAVE menu opens on SAVE of a sound
        h_turn(EN_SELECT, 1);                     // SET
        h_turn(EN_PRESETS, 0);
        h_press(BT_SAVE);                         // and does it
        h_poll(4000);
        CHECK(slot_used[1] || slot_used[2] || slot_used[3]);
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    CHECK(slot_used[1] || slot_used[2] || slot_used[3]);
    h_clean();
}

// a power cut at operation k of the autosave: the state that comes back is the old one or the new one, never a mix
static void sc_power_cut_at_every_operation_of_the_autosave(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_turn(EN_K1, 3);
        h_cut_after(h_param);
        h_poll(5000);
        if (h_flash_budget > 0) { CHECK(h_flash_ops >= 2); h_power_back(); exit(SC_DONE); }   // fewer operations than k: done
        h_flash_budget = -1;
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    CHECK(patches[2].cutoff == 90 || patches[2].cutoff == 102);
    CHECK(selected == 2);
    h_clean();
}

static void h_make_pattern(int note)              // a pattern with one note on step 1 of part 4's lane (index 2)
{
    uint32_t f = irq_save();
    sq_clear(&pattern);
    pattern.synth[2][0].count = 1;
    pattern.synth[2][0].note[0] = (uint8_t)note;
    pattern_touched();
    irq_restore(f);
}
static int h_pattern_note(void) { return pattern.synth[2][0].count ? pattern.synth[2][0].note[0] : -1; }

// SAVE menu: kind 0 sound, 1 set, 2 pattern; place 0..: where (-1: as the menu offers); SAVE does it. Opens on SAVE.
static void h_save_menu_do(int kind, int place)
{
    h_press(BT_SAVE);
    for (int i = 0; i < kind; i++) h_turn(EN_SELECT, 1);
    if (place >= 0) { h_turn(EN_PRESETS, -40); if (place) h_turn(EN_PRESETS, place); }
    h_press(BT_SAVE);
}

// the bank place a pattern save goes to is either empty or holds the whole pattern: never a half
static void sc_power_cut_at_every_operation_of_a_bank_pattern_save(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_make_pattern(61);
        h_cut_after(h_param);                     // armed before the save: the writes happen as soon as it is quiet
        h_save_menu_do(2, -1);
        h_poll(6000);
        if (h_flash_budget > 0) { CHECK(h_flash_ops >= 3 && (bankpat_used & 1u)); h_power_back(); exit(SC_DONE); }   // it did write: the bank place is marked
        h_flash_budget = -1;
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    if (bankpat_used & 1u) {                      // the bank place says it holds a pattern: it must be the whole one
        sq_pattern_t got;
        const int n = pat_read(&st_io, PAT_BANK1, pat_buf, (int)sizeof pat_buf);
        CHECK(n > 0 && pp_unpack(&got, pat_buf, n) && got.synth[2][0].count == 1 && got.synth[2][0].note[0] == 61);
    }
    h_clean();
}

static void sc_power_cut_at_every_operation_of_a_set_save(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_turn(EN_K1, 4);                         // cutoff 106: the set's sound
        h_make_pattern(62);
        h_cut_after(h_param);                     // armed before the save: the writes happen as soon as it is quiet
        h_save_menu_do(1, -1);
        h_poll(6000);
        if (h_flash_budget > 0) { CHECK(h_flash_ops >= 6 && (slot_used[1] || slot_used[2] || slot_used[3])); h_power_back(); exit(SC_DONE); }
        h_flash_budget = -1;
        h_power_cycle(2);
    }
    h_load_flash();
    h_boot();
    for (int o = 1; o < STORE_OBJECTS; o++)
        if (slot_used[o]) {                       // a set that exists loads whole: its sound, and its pattern or none
            state_t s;
            CHECK(store_load(&st_io, o, &s) && s.patch[2][SP_CUTOFF] == 106);
            const int n = pat_read(&st_io, PAT_SET1 + o - 1, pat_buf, (int)sizeof pat_buf);
            if (n > 0) { sq_pattern_t got; CHECK(pp_unpack(&got, pat_buf, n) && got.synth[2][0].note[0] == 62); }
        }
    h_clean();
}

static void h_make_full_pattern(void)             // too much for 4 KB packed: every step of every part at full detail
{
    uint32_t f = irq_save();
    sq_clear(&pattern);
    for (int t = 0; t < SQ_TRACKS; t++) pattern.length[t] = 64;
    for (int t = 0; t < SQ_SYNTHS; t++)
        for (int i = 0; i < 64; i++) {
            sq_step_t *x = &pattern.synth[t][i];
            x->count = 4; x->velocity = 50; x->length = 30; x->nudge = -3; x->chance = 60; x->ratchet = 2;
            for (int n = 0; n < 4; n++) { x->note[n] = (uint8_t)(40 + n); x->lock[n].id = (uint8_t)n; x->lock[n].value = 5; }
        }
    pattern_touched();
    irq_restore(f);
}
static int h_set_pattern_note(int slot)           // the note of the pattern a set holds on step 1 of lane 2, -1 none or unreadable
{
    sq_pattern_t got;
    const int n = pat_read(&st_io, PAT_SET1 + slot - 1, pat_buf, (int)sizeof pat_buf);
    if (n <= 0 || !pp_unpack(&got, pat_buf, n) || !got.synth[2][0].count) return -1;
    return got.synth[2][0].note[0];
}

// ---- the findings of the review: red until the fixes (Task 3 of the plan)
static void sc_a_set_save_with_a_too_full_pattern_leaves_no_stale_pattern(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    h_make_pattern(62);
    h_save_menu_do(1, 0);
    h_poll(4000);
    CHECK(h_set_pattern_note(1) == 62);
    h_make_full_pattern();
    h_save_menu_do(1, 0);                            // the same set again, with a pattern too full to keep
    h_poll(4000);
    CHECK(h_set_pattern_note(1) == -1);           // not the old pattern under the new sounds
    h_clean();
}

static void sc_clear_and_undo_of_a_set_leave_its_pattern(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    h_make_pattern(62);
    h_save_menu_do(1, 0);
    h_poll(4000);
    CHECK(slot_used[1] && h_set_pattern_note(1) == 62);
    h_press(BT_SAVE);                             // CLEAR the set
    h_turn(EN_SELECT, 1);
    h_turn(EN_ALGORITHM, 1);                      // one step a turn: LOAD, then CLEAR
    h_turn(EN_ALGORITHM, 1);
    h_turn(EN_PRESETS, -40);
    h_press(BT_SAVE);
    h_poll(4000);
    CHECK(!slot_used[1]);
    h_press(BT_GLO);                              // undo on GLO: SEL
    h_press(BT_SEL);
    h_poll(4000);
    CHECK(slot_used[1] && h_set_pattern_note(1) == 62);
    h_clean();
}

static void sc_a_power_cut_in_a_set_pattern_write_keeps_the_old_one(int phase)
{
    if (phase == 1) {
        h_blank();
        h_boot();
        h_make_pattern(62);
        h_save_menu_do(1, 0);
        h_poll(4000);
        CHECK(h_set_pattern_note(1) == 62);
        h_power_cycle(2);
    }
    if (phase == 2) {
        h_load_flash();
        h_boot();
        h_make_pattern(63);
        h_cut_after(h_param);                     // armed before the save: the writes happen as soon as it is quiet
        h_save_menu_do(1, 0);
        h_poll(6000);
        if (h_flash_budget > 0) { CHECK(h_flash_ops >= 3); h_power_back(); exit(SC_DONE); }
        h_flash_budget = -1;
        h_power_cycle(3);
    }
    h_load_flash();
    h_boot();
    CHECK(h_set_pattern_note(1) == 62 || h_set_pattern_note(1) == 63);     // the old pattern or the new one: never lost
    h_clean();
}

static void sc_a_failed_autosave_is_tried_again(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    h_turn(EN_K1, 3);
    h_cut_after(0);                               // the chip refuses every write
    h_poll(5000);
    CHECK(h_flash_ops > 0);
    h_power_back();
    h_poll(12000);                                // no further change: it must try again by itself
    state_t s;
    CHECK(store_load(&st_io, 0, &s) && s.patch[2][SP_CUTOFF] == 102);
    h_clean();
}

static void sc_a_record_from_a_newer_firmware_is_refused(int phase)
{
    (void)phase;
    h_blank();
    state_t s;
    state_defaults(&s);
    s.patch[2][SP_CUTOFF] = 50;
    store_write_record(&st_io, store_pair(0), 0, STORE_VERSION + 1, 1, (const uint8_t *)&s, sizeof s);   // written; read back it is refused (-3)
    CHECK(h_flash[store_pair(0)] != 0xFF);
    h_boot();
    CHECK(patches[2].cutoff == 90);               // the record's 50 is not taken
    h_clean();
}

static void sc_a_newer_record_is_neither_loaded_nor_overwritten(int phase)
{
    (void)phase;
    h_blank();
    state_t s;
    state_defaults(&s);
    s.patch[2][SP_CUTOFF] = 70;
    store_write_record(&st_io, store_pair(0), 0, STORE_VERSION, 1, (const uint8_t *)&s, sizeof s);        // an older copy that is whole
    s.patch[2][SP_CUTOFF] = 50;
    store_write_record(&st_io, store_pair(0), 1, STORE_VERSION + 1, 2, (const uint8_t *)&s, sizeof s);    // the newer firmware's
    const uint32_t newer = store_pair(0) + STORE_SECTOR;
    uint8_t before[64];
    memcpy(before, &h_flash[newer], sizeof before);
    h_boot();
    CHECK(patches[2].cutoff == 90);               // neither: the older copy is not "the last save" any more
    h_turn(EN_K1, 3);
    h_poll(9000);                                 // the autosave tries, and must leave the newer record alone
    CHECK(memcmp(before, &h_flash[newer], sizeof before) == 0);
    h_clean();
}

static void sc_a_bad_pattern_load_leaves_a_pattern_too_full_to_keep(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    h_make_full_pattern();                           // too full to keep for undo
    const int notes_before = pattern.synth[2][0].count;
    uint8_t bad[12] = {3, 50, 16, 16, 16, 16, 16, 16, 16, 16, 16, 0};   // a pack of a version this firmware does not read
    int sum = 0;
    for (int i = 0; i < 11; i++) sum += bad[i];
    bad[11] = (uint8_t)~sum;
    CHECK(pattern_load_packed(bad, 12) == 0);
    CHECK(pattern.synth[2][0].count == notes_before && notes_before > 0);   // the old one stays
    h_clean();
}

static void h_count_in_setup(int bars)
{
    h_blank();
    h_boot();
    h_press(BT_SEQ);                              // the step view: PRESETS is the count-in there
    for (int i = 0; i < bars; i++)
        h_turn(EN_PRESETS, 1);
}

static void sc_count_in_comes_before_a_recording_starts(int phase)
{
    (void)phase;
    h_count_in_setup(1);
    h_press(BT_REC);
    h_turn(EN_K1, 2);                             // a change waiting to be saved: nothing is written during the count
    h_press(BT_PLAY);
    CHECK(!seq_running && ci.on);                 // counting
    h_flash_ops = 0;
    h_poll(1200);                                 // 120 BPM: a bar is 2 s
    CHECK(!seq_running && ci.on && h_flash_ops == 0);
    h_poll(1400);
    CHECK(seq_running && !ci.on);                 // the sequencer started at the end of the bar
    CHECK(h_clicks[1] == 1 && h_clicks[0] == 3);  // four clicks: the first of the bar stronger
    h_press(BT_PLAY);
    h_clean();
}

static void sc_play_during_the_count_cancels_it(int phase)
{
    (void)phase;
    h_count_in_setup(2);
    h_press(BT_REC);
    h_press(BT_PLAY);
    CHECK(ci.on);
    h_poll(700);
    h_press(BT_PLAY);
    CHECK(!ci.on && !seq_running);
    h_poll(6000);
    CHECK(!ci.on && !seq_running);                // and it does not start by itself later
    h_clean();
}

static void sc_without_recording_or_with_the_count_off_play_starts_at_once(int phase)
{
    (void)phase;
    h_count_in_setup(1);
    h_press(BT_PLAY);                             // REC not armed
    CHECK(seq_running && !ci.on);
    h_press(BT_PLAY);
    h_poll(200);
    h_turn(EN_PRESETS, -1);                       // 1 -> OFF
    h_press(BT_REC);
    h_press(BT_PLAY);
    CHECK(seq_running && !ci.on);
    h_press(BT_PLAY);
    h_clean();
}

static void sc_keys_during_the_count_are_not_recorded(int phase)
{
    (void)phase;
    h_count_in_setup(1);
    h_press(BT_REC);
    h_press(BT_PLAY);
    CHECK(ci.on);
    h_key(5, 1);
    h_key(5, 0);
    h_press(BT_PLAY);                             // cancel
    CHECK(!seq_running);
    for (int t = 0; t < SQ_TRACKS; t++)
        for (int st = 0; st < SQ_STEPS; st++)
            if (t < SQ_SYNTHS) CHECK(pattern.synth[t][st].count == 0);
    h_clean();
}

static void sc_the_count_in_setting_is_kept(int phase)
{
    if (phase == 2) {
        h_load_flash();
        h_boot();
        CHECK(countin_bars == 2);
        h_clean();
        return;
    }
    h_count_in_setup(2);
    h_poll(9000);
}

// a bank of three patterns (notes 61, 62, 63 in places 1..3) and the chain slot -> repeats given
static void h_song_setup(int n, const int *slot, const int *reps)
{
    h_blank();
    h_boot();
    for (int i = 0; i < 3; i++) {
        h_make_pattern(61 + i);
        h_save_menu_do(2, i);
        h_poll(3000);
    }
    h_make_pattern(40);                           // the pattern in RAM when the chain starts: it is replaced
    uint32_t f = irq_save();
    song_defaults(&song);
    song.on = 1;
    song.len = (uint8_t)n;
    for (int i = 0; i < n; i++) { song.e[i][0] = (uint8_t)slot[i]; song.e[i][1] = (uint8_t)reps[i]; }
    irq_restore(f);
}

static void sc_the_chain_plays_in_order_repeats_and_loops_on_bar_lines(int phase)
{
    (void)phase;
    const int slot[] = {1, 2, 3}, reps[] = {2, 1, 1};
    h_song_setup(3, slot, reps);
    h_flash_ops = 0;
    h_press(BT_PLAY);
    CHECK(seq_running);
    h_poll(500);   CHECK(h_pattern_note() == 61);          // 120 BPM: a bar of 16 steps is 2 s
    h_poll(2000);  CHECK(h_pattern_note() == 61);          // its second bar: no switch
    h_poll(2000);  CHECK(h_pattern_note() == 62);
    h_poll(2000);  CHECK(h_pattern_note() == 63);
    h_poll(2000);  CHECK(h_pattern_note() == 61);          // round again
    CHECK(seq_running && h_flash_ops == 0);                // only reads while it plays
    CHECK(h_switches == 3);                                // at 4, 6 and 8 s
    for (int i = 0; i < h_switches; i++) CHECK(h_switch_tick[i] % 384u == 0);   // each on a bar line (4 beats of 96 ticks)
    h_press(BT_PLAY);
    h_clean();
}

static void sc_a_chain_skips_empty_slots_and_song_off_plays_the_pattern_as_it_is(int phase)
{
    (void)phase;
    const int slot[] = {1, 9, 3}, reps[] = {1, 1, 1};     // place 9 of the bank is empty
    h_song_setup(3, slot, reps);
    h_press(BT_PLAY);
    h_poll(500);   CHECK(h_pattern_note() == 61);
    h_poll(2000);  CHECK(h_pattern_note() == 63);         // the empty one is passed over
    h_poll(2000);  CHECK(h_pattern_note() == 61);
    h_press(BT_PLAY);
    h_poll(300);
    uint32_t f = irq_save();
    song.on = 0;
    irq_restore(f);
    h_make_pattern(50);
    h_press(BT_PLAY);
    h_poll(5000);
    CHECK(h_pattern_note() == 50 && h_switches == 2);     // no new switches: the pattern as it is
    h_press(BT_PLAY);
    h_clean();
}

static void sc_stop_and_play_starts_the_chain_again_and_no_note_hangs(int phase)
{
    (void)phase;
    const int slot[] = {1, 2}, reps[] = {1, 1};
    h_song_setup(2, slot, reps);
    h_press(BT_PLAY);
    h_poll(2500);  CHECK(h_pattern_note() == 62);
    h_press(BT_PLAY);                                     // stop
    h_poll(1500);
    CHECK(!seq_running && !music_on());                   // nothing is left sounding
    h_press(BT_PLAY);                                     // and again: from the first entry
    h_poll(500);   CHECK(h_pattern_note() == 61);
    h_press(BT_PLAY);
    h_clean();
}

static void sc_the_chain_is_kept(int phase)
{
    if (phase == 2) {
        h_load_flash();
        h_boot();
        CHECK(song.on == 1 && song.len == 2 && song.e[0][0] == 3 && song.e[0][1] == 2 && song.e[1][0] == 1);
        h_clean();
        return;
    }
    h_blank();
    h_boot();
    uint32_t f = irq_save();
    song_defaults(&song);
    song.on = 1; song.len = 2;
    song.e[0][0] = 3; song.e[0][1] = 2; song.e[1][0] = 1;
    irq_restore(f);
    state_changed = 1;
    h_turn(EN_K1, 1);                                     // a change: the autosave goes
    h_poll(9000);
}

static void sc_the_song_page_builds_a_chain_with_the_knobs_and_keys(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    fm1_in.buttons |= 1u << BT_SEL;               // SEL + SEQ opens the page
    h_press(BT_SEQ);
    fm1_in.buttons &= ~(1u << BT_SEL);
    h_poll(30);
    CHECK(panel.page == PG_SONG);
    h_turn(EN_K1, 3);                             // the place after the last: turning up adds an entry (pattern 1, then 2, 3)
    CHECK(song.len == 1 && song.e[0][0] == 1);
    h_turn(EN_K1, 1);
    CHECK(song.e[0][0] == 2);
    h_turn(EN_K1 + 1, 1);                         // K2: repeats
    CHECK(song.e[0][1] == 2);
    h_turn(EN_SELECT, 1);                         // the cursor to the place after the last
    h_turn(EN_K1, 1);
    CHECK(song.len == 2 && song.e[1][0] == 1);
    h_turn(EN_K1 + 3, 1);                         // K4: song on
    CHECK(song.on == 1);
    h_key(3, 1); h_key(3, 0);                     // a white key jumps to entry 1 (key index 0 is the lowest F: the first white key)
    h_turn(EN_K1 + 2, 1);                         // K3 right: insert a copy of the entry under the cursor
    CHECK(song.len >= 2);
    h_turn(EN_K1 + 2, -1);                        // K3 left: delete it
    h_press(BT_HOME);
    CHECK(panel.page == PG_HOME);
    h_poll(9000);                                 // and the autosave keeps it
    state_t s;
    CHECK(store_load(&st_io, 0, &s) && s.song.on == 1 && s.song.len == song.len && s.song.e[0][0] == 2);
    h_clean();
}

static void sc_the_demo_song_loads_from_an_empty_chain_and_plays_round(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    for (int n = 0; n < DEMO_PATTERNS; n++) {      // every demo pattern: drums, a bass, lengths, and nothing out of range
        sq_pattern_t p;
        demo_pattern(n, &p);
        int hits = 0, notes = 0;
        for (int st = 0; st < SQ_STEPS; st++) {
            for (int l = 0; l < SQ_LANES; l++) { CHECK(p.drum[st][l].velocity <= 127); hits += p.drum[st][l].velocity > 0; }
            for (int t = 0; t < SQ_SYNTHS; t++) { CHECK(p.synth[t][st].count <= SQ_NOTES); for (int k = 0; k < p.synth[t][st].count; k++) { CHECK(p.synth[t][st].note[k] < 128); notes++; } }
        }
        CHECK(hits >= 3 && notes >= 3 && p.length[0] == DEMO_LEN[n] && p.length[SQ_DRUMS] == DEMO_LEN[n]);
    }
    fm1_in.buttons |= 1u << BT_SEL;
    h_press(BT_SEQ);
    fm1_in.buttons &= ~(1u << BT_SEL);
    h_poll(30);
    CHECK(panel.page == PG_SONG && song.len == 0);
    h_turn(EN_K1 + 2, 1);                          // K3 right on the empty chain: the demo song
    CHECK(song.len == DEMO_CHAIN_LEN && song.on == 1 && song.e[0][0] == SONG_BANK + 1);
    CHECK((int)(tempo_bpm(&tempo) + 0.5f) == DEMO_TEMPO);
    h_press(BT_HOME);
    h_flash_ops = 0;
    h_press(BT_PLAY);
    h_poll(500);
    CHECK(seq_running && pattern.drum[0][0].velocity > 0 && pattern.synth[0][0].count == 1);   // D1 plays: a kick and the bass on step 1
    h_poll(16000);                                  // about nine bars: all six entries and round again
    CHECK(h_switches >= 5 && seq_running && h_flash_ops == 0);
    for (int i = 0; i < h_switches; i++) CHECK(h_switch_tick[i] % 384u == 0);
    h_press(BT_PLAY);
    h_poll(1500);
    CHECK(!music_on());
    h_clean();
}

static void sc_adding_an_entry_while_the_chain_plays_does_not_stick_it(int phase)
{
    (void)phase;
    const int slot[] = {1, 2, 3}, reps[] = {1, 1, 1};
    h_song_setup(3, slot, reps);
    h_press(BT_PLAY);
    h_poll(4500);                                         // entry 3 (note 63) plays; entry 1 is already waiting
    CHECK(h_pattern_note() == 63);
    fm1_in.buttons |= 1u << BT_SEL; h_press(BT_SEQ); fm1_in.buttons &= ~(1u << BT_SEL); h_poll(30);
    for (int i = 0; i < 3; i++) h_turn(EN_SELECT, 1);     // the cursor to NEW
    h_turn(EN_K1, 1); h_turn(EN_K1, 1);                   // add an entry, then pattern 2
    CHECK(song.len == 4 && song.e[3][0] == 2);
    h_press(BT_HOME);
    h_poll(2000);                                         // the bar of entry 3 ends: the new entry follows
    CHECK(h_pattern_note() == 62);
    h_poll(2000);  CHECK(h_pattern_note() == 61);         // and the chain goes round
    h_press(BT_PLAY);
    h_clean();
}

static void sc_a_load_or_init_during_the_start_wait_leaves_nothing_stuck(int phase)
{
    (void)phase;
    const int slot[] = {1}, reps[] = {1};
    h_song_setup(1, slot, reps);
    state_t s;
    state_defaults(&s);
    song_run = song_wait = 1;                             // PLAY was taken, the first pattern not yet brought
    song_cur = 9;
    song_apply(&s);
    CHECK(!song_run && !song_wait && song_cur == 0);      // let go, and the cursor back inside the empty chain
    h_clean();
}

static void sc_a_bank_place_saved_while_the_chain_plays_is_what_plays(int phase)
{
    (void)phase;
    const int slot[] = {1, 2, 4}, reps[] = {1, 1, 1};
    h_song_setup(3, slot, reps);
    h_press(BT_PLAY);
    h_poll(500);
    h_make_pattern(70);                                   // a new pattern, saved to place 4 while it all plays
    h_save_menu_do(2, 3);
    h_poll(4000);                                         // entry 3: the write waits for silence, the chain must not wait for it
    CHECK(h_pattern_note() == 70 && h_switches >= 2);
    h_press(BT_PLAY);
    h_clean();
}

static void sc_starting_the_chain_keeps_the_working_pattern_for_undo(int phase)
{
    (void)phase;
    const int slot[] = {1, 2}, reps[] = {1, 1};
    h_song_setup(2, slot, reps);                          // 40 is in RAM
    h_press(BT_PLAY);
    h_poll(500);
    CHECK(h_pattern_note() == 61);
    h_press(BT_PLAY);
    h_poll(300);
    CHECK(pattern_undo() && h_pattern_note() == 40);      // the pattern that was there comes back
    h_clean();
}

static void sc_the_dubstep_demo_loads_and_plays_32_steps_with_its_locks(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    fm1_in.buttons |= 1u << BT_SEL; h_press(BT_SEQ); fm1_in.buttons &= ~(1u << BT_SEL); h_poll(30);
    CHECK(panel.page == PG_SONG && song.len == 0);
    h_turn(EN_K1 + 2, -1);                         // K3 left on the empty chain
    CHECK(song.len == 1 && song.on == 1 && song.e[0][0] == SONG_BANK + DEMO_PATTERNS);
    CHECK((int)(tempo_bpm(&tempo) + 0.5f) == DEMO_DUB_TEMPO);
    h_press(BT_HOME);
    h_press(BT_PLAY);
    h_poll(600);
    CHECK(seq_running && pattern.length[0] == 32 && pattern.length[SQ_DRUMS] == 32 && pattern.swing == 50);
    int locked = 0;
    for (int st = 0; st < 32; st++) if (pattern.synth[1][st].count == 1 && pattern.synth[1][st].lock[0].id == SP_CUTOFF && pattern.synth[1][st].lock[1].id == SP_TIMBRE) locked++;
    CHECK(locked == 30);                           // a cutoff and a timbre lock on every wobble note (not on the two snare holes)
    CHECK(pattern.drum[28][5].ratchet == 2 && pattern.drum[8][1].velocity > 0);
    h_poll(8000);                                  // a bar of 32 steps at 140 BPM is 3.4 s: it goes round, from the chain
    CHECK(seq_running && h_flash_ops == 0);
    h_press(BT_PLAY);
    h_poll(1500);
    CHECK(!music_on());
    h_clean();
}

static void sc_factory_reset_erases_the_saved_area_and_only_that(int phase)
{
    if (phase == 2) {
        h_load_flash();
        h_boot();
        CHECK(patches[2].cutoff == 90 && !slot_used[1] && !(bankpat_used & 1u) && pattern.synth[2][0].count == 0);
        h_clean();
        return;
    }
    memset(h_flash, 0x5A, sizeof h_flash);        // anything outside the saved area: kits, code, whatever
    for (uint32_t i = PAT_BASE; i < STORE_BASE + STORE_OBJECTS * 2u * STORE_SECTOR; i++) h_flash[i] = 0xFF;
    h_boot();
    h_make_pattern(62);
    h_turn(EN_K1, 3);
    h_save_menu_do(1, 0);
    h_save_menu_do(2, 0);
    h_poll(9000);
    CHECK(slot_used[1] && (bankpat_used & 1u));
    CHECK(factory_reset() == 0);
    for (uint32_t i = 0; i < sizeof h_flash; i++) {
        const int inside = i >= PAT_BASE && i < STORE_BASE + STORE_OBJECTS * 2u * STORE_SECTOR;
        CHECK(h_flash[i] == (inside ? 0xFF : 0x5A));
    }
    h_clean();
    h_power_cycle(2);                             // and the unit starts again from the defaults
}

static void sc_a_pattern_edit_that_changes_nothing_is_not_written_again(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    h_make_pattern(62);
    h_poll(6000);
    CHECK(h_flash_ops > 0);
    h_flash_ops = 0;
    h_make_pattern(62);                           // an edit that puts the pattern back exactly as it was
    h_poll(6000);
    CHECK(h_flash_ops == 0);
    h_make_pattern(63);
    h_poll(6000);
    CHECK(h_flash_ops > 0);                       // a real change is written
    h_clean();
}

static void sc_a_failing_autosave_keeps_saying_so(int phase)
{
    (void)phase;
    h_blank();
    h_boot();
    h_cut_after(0);                               // the chip refuses every write, for good
    for (int i = 0; i < 9; i++) {
        h_turn(EN_K1, i & 1 ? -1 : 1);
        h_poll(3300);                             // 3 s of peace, then the write, then the note
    }
    CHECK(autosave_failed_until != 0);            // it still says so after more failures than it retries
    h_power_back();
    h_poll(12000);
    state_t s;
    CHECK(store_load(&st_io, 0, &s));             // and once the chip works, the next change is kept again
    h_clean();
}

typedef struct { const char *name; void (*fn)(int phase); int sweep; int red; } sc_t;
static const sc_t SC[] = {
    {"boot_on_blank_flash_gives_defaults", sc_boot_on_blank_flash_gives_defaults, 0, 0},
    {"autosave_after_a_knob_turn_survives_power_off", sc_autosave_after_a_knob_turn_writes_when_quiet_and_survives_power_off, 0, 0},
    {"nothing_is_written_while_a_key_is_held_or_the_sequencer_runs", sc_nothing_is_written_while_a_key_is_held_or_the_sequencer_runs, 0, 0},
    {"a_set_saved_comes_back_after_power_off", sc_a_set_saved_comes_back_after_power_off, 0, 0},
    {"power_cut_at_every_operation_of_the_autosave", sc_power_cut_at_every_operation_of_the_autosave, 1, 0},
    {"power_cut_at_every_operation_of_a_bank_pattern_save", sc_power_cut_at_every_operation_of_a_bank_pattern_save, 1, 0},
    {"power_cut_at_every_operation_of_a_set_save", sc_power_cut_at_every_operation_of_a_set_save, 1, 0},
    {"a_set_save_with_a_too_full_pattern_leaves_no_stale_pattern", sc_a_set_save_with_a_too_full_pattern_leaves_no_stale_pattern, 0, 0},
    {"clear_and_undo_of_a_set_leave_its_pattern", sc_clear_and_undo_of_a_set_leave_its_pattern, 0, 0},
    {"a_power_cut_in_a_set_pattern_write_keeps_the_old_one", sc_a_power_cut_in_a_set_pattern_write_keeps_the_old_one, 1, 0},
    {"count_in_comes_before_a_recording_starts", sc_count_in_comes_before_a_recording_starts, 0, 0},
    {"play_during_the_count_cancels_it", sc_play_during_the_count_cancels_it, 0, 0},
    {"without_recording_or_with_the_count_off_play_starts_at_once", sc_without_recording_or_with_the_count_off_play_starts_at_once, 0, 0},
    {"keys_during_the_count_are_not_recorded", sc_keys_during_the_count_are_not_recorded, 0, 0},
    {"the_count_in_setting_is_kept", sc_the_count_in_setting_is_kept, 0, 0},
    {"the_chain_plays_in_order_repeats_and_loops_on_bar_lines", sc_the_chain_plays_in_order_repeats_and_loops_on_bar_lines, 0, 0},
    {"a_chain_skips_empty_slots_and_song_off_plays_the_pattern_as_it_is", sc_a_chain_skips_empty_slots_and_song_off_plays_the_pattern_as_it_is, 0, 0},
    {"stop_and_play_starts_the_chain_again_and_no_note_hangs", sc_stop_and_play_starts_the_chain_again_and_no_note_hangs, 0, 0},
    {"the_chain_is_kept", sc_the_chain_is_kept, 0, 0},
    {"the_song_page_builds_a_chain_with_the_knobs_and_keys", sc_the_song_page_builds_a_chain_with_the_knobs_and_keys, 0, 0},
    {"the_demo_song_loads_from_an_empty_chain_and_plays_round", sc_the_demo_song_loads_from_an_empty_chain_and_plays_round, 0, 0},
    {"adding_an_entry_while_the_chain_plays_does_not_stick_it", sc_adding_an_entry_while_the_chain_plays_does_not_stick_it, 0, 0},
    {"a_load_or_init_during_the_start_wait_leaves_nothing_stuck", sc_a_load_or_init_during_the_start_wait_leaves_nothing_stuck, 0, 0},
    {"a_bank_place_saved_while_the_chain_plays_is_what_plays", sc_a_bank_place_saved_while_the_chain_plays_is_what_plays, 0, 0},
    {"starting_the_chain_keeps_the_working_pattern_for_undo", sc_starting_the_chain_keeps_the_working_pattern_for_undo, 0, 0},
    {"the_dubstep_demo_loads_and_plays_32_steps_with_its_locks", sc_the_dubstep_demo_loads_and_plays_32_steps_with_its_locks, 0, 0},
    {"factory_reset_erases_the_saved_area_and_only_that", sc_factory_reset_erases_the_saved_area_and_only_that, 0, 0},
    {"a_pattern_edit_that_changes_nothing_is_not_written_again", sc_a_pattern_edit_that_changes_nothing_is_not_written_again, 0, 0},
    {"a_failing_autosave_keeps_saying_so", sc_a_failing_autosave_keeps_saying_so, 0, 0},
    {"a_failed_autosave_is_tried_again", sc_a_failed_autosave_is_tried_again, 0, 0},
    {"a_record_from_a_newer_firmware_is_refused", sc_a_record_from_a_newer_firmware_is_refused, 0, 0},
    {"a_newer_record_is_neither_loaded_nor_overwritten", sc_a_newer_record_is_neither_loaded_nor_overwritten, 0, 0},
    {"a_bad_pattern_load_leaves_a_pattern_too_full_to_keep", sc_a_bad_pattern_load_leaves_a_pattern_too_full_to_keep, 0, 0},
};

static int run_child(const char *name, int phase, int param, const char *file)
{
    pid_t pid = fork();
    int st = 0;
    if (pid == 0) {
        char ph[8], pa[16];
        snprintf(ph, sizeof ph, "%d", phase);
        snprintf(pa, sizeof pa, "%d", param);
        execl(h_self, h_self, name, ph, pa, file, (char *)0);
        _exit(127);
    }
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 99;
}

int main(int argc, char **argv)
{
    unsigned i;
    int failed = 0, n = 0;
    h_self = argv[0];
    if (argc >= 5) {                              // one scenario, one phase
        h_name = argv[1];
        h_param = atoi(argv[3]);
        snprintf(h_flashfile, sizeof h_flashfile, "%s", argv[4]);
        for (i = 0; i < sizeof SC / sizeof *SC; i++)
            if (!strcmp(SC[i].name, h_name)) {
                SC[i].fn(atoi(argv[2]));
                exit(0);
            }
        fprintf(stderr, "no scenario %s\n", h_name);
        return 1;
    }
    for (i = 0; i < sizeof SC / sizeof *SC; i++) {
        char file[300];
        int k, rc = 0;
        snprintf(file, sizeof file, "/tmp/fm1_harness_%d_%u.flash", (int)getpid(), i);
        for (k = 0; k < (SC[i].sweep ? 400 : 1); k++) {
            remove(file);
            rc = run_child(SC[i].name, 1, k, file);
            if (rc == SC_DONE) { rc = 0; break; }
            if (rc) break;
        }
        remove(file);
        n++;
        if (SC[i].red) {
            if (rc) printf("red  %s (known: the fix is still to come)\n", SC[i].name);
            else { printf("FAIL %s is green but marked red: remove the mark\n", SC[i].name); failed++; }
        } else if (rc) {
            printf("FAIL %s (parameter %d, exit %d)\n", SC[i].name, k, rc);
            failed++;
        } else {
            printf("ok   %s%s\n", SC[i].name, SC[i].sweep ? " (every cut)" : "");
        }
    }
    printf("harness: %s (%d scenarios)\n", failed ? "FAILED" : "ok", n);
    return failed ? 1 : 0;
}
