// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/store.h"

// A fake 1 MiB flash: erase sets 0xFF, programming only clears bits, and the power can fail after `budget` bytes.
static uint8_t flash[0x100000];
static long budget = -1;                          // bytes that may still change; -1 = no limit
static int fk_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst, flash + off, n); return 0; }
static void inside(uint32_t off, uint32_t n) { assert(off >= SOUNDS_BASE && off + n <= 0xE0000u); }
static int fk_erase(uint32_t off) {
    inside(off, 4096);
    assert(!(off & 4095u));
    for (uint32_t i = 0; i < 4096; i++) {
        if (budget == 0) return -1;
        if (budget > 0) budget--;
        flash[off + i] = 0xFF;
    }
    return 0;
}
static int fk_prog(uint32_t off, const void *src, uint32_t n) {
    inside(off, n);
    for (uint32_t i = 0; i < n; i++) {
        if (budget == 0) return -1;
        if (budget > 0) budget--;
        flash[off + i] &= ((const uint8_t *)src)[i];
    }
    return 0;
}
static const flash_io_t io = {fk_read, fk_erase, fk_prog};
static void blank(void) { memset(flash, 0xFF, sizeof flash); budget = -1; }

static state_t sample(int k) {
    state_t s;
    memset(&s, 0, sizeof s);
    s.selected = (uint8_t)(k % 3);
    s.slot = (uint8_t)(k % 9);
    s.kit = (uint8_t)(k % 3);
    for (int l = 0; l < 8; l++) { s.lane[l][0] = (uint8_t)(l + k); s.lane[l][1] = 64; s.lane[l][2] = 127; }
    for (int l = 0; l < 8; l++) for (int i = 0; i < 5; i++) s.shape[l][i] = (uint8_t)((l * 5 + i + k) % 128);
    for (int p = 0; p < 3; p++)
        for (int i = 0; i < 11; i++) s.patch[p][i] = (uint8_t)((k * 7 + p * 11 + i) % 128);
    for (int p = 0; p < 3; p++) s.patch[p][4] = (uint8_t)(k % 3);    // the filter mode
    for (int p = 0; p < 3; p++) {
        s.ext[p][SP_BEND - 11] = 2; s.at[p] = 1;
        for (int i = 0; i < SP_STORED; i++) s.edit[p][i] = PARAMS[i].def;
    }
    for (int p = 0; p < 2; p++) {
        s.at2[p] = 1;
        for (int i = 0; i < SP_STORED; i++) s.v2[p][i] = s.edit2[p][i] = PARAMS[i].def;
        s.v2[p][SP_CUTOFF] = (uint8_t)((k + p) % 128);
    }
    memcpy(s.fx, FX_DEFAULT, FX_COUNT);
    s.bpm = BPM_DEFAULT;
    s.seq_sync = SYNC_CLOCK;
    for (int p = 0; p < 5; p++) { arp_set_t d; arp_set_defaults(&d); memcpy(s.arp[p], &d, sizeof d); }
    song_defaults(&s.song);
    return s;
}
static int same(const state_t *a, const state_t *b) { return !memcmp(a, b, sizeof *a); }

static void blank_flash_is_empty(void) {
    state_t out; blank();
    for (int o = 0; o < STORE_OBJECTS; o++) assert(!store_load(&io, o, &out));
}
static void save_then_load_round_trips(void) {
    blank();
    for (int o = 0; o < STORE_OBJECTS; o++) { state_t s = sample(o); assert(store_save(&io, o, &s) == 0); }
    for (int o = 0; o < STORE_OBJECTS; o++) { state_t s = sample(o), out; assert(store_load(&io, o, &out) && same(&s, &out)); }
}
static void second_save_uses_the_other_copy_and_wins(void) {
    blank();
    state_t a = sample(1), b = sample(2), c = sample(3), out;
    uint8_t first[4096];
    assert(store_save(&io, 4, &a) == 0);
    memcpy(first, flash + STORE_BASE + 8 * 4096, 4096);
    assert(store_save(&io, 4, &b) == 0);
    assert(!memcmp(first, flash + STORE_BASE + 8 * 4096, 4096));    // the first copy was left alone
    assert(store_load(&io, 4, &out) && same(&out, &b));
    assert(store_save(&io, 4, &c) == 0 && store_load(&io, 4, &out) && same(&out, &c));
}
static void cut_at_any_byte_keeps_the_previous_copy(void) {
    state_t a = sample(5), b = sample(6), c = sample(7), out;
    for (long cut = 0; cut < 4096 + 128; cut++) {
        blank();
        assert(store_save(&io, 2, &a) == 0 && store_save(&io, 2, &b) == 0);
        budget = cut;
        const int rc = store_save(&io, 2, &c);
        budget = -1;
        assert(store_load(&io, 2, &out));
        assert(same(&out, &b) || same(&out, &c));
        assert(rc != 0 || same(&out, &c));        // reported success means it is there
    }
}
static void damaged_or_foreign_data_is_empty(void) {
    state_t a = sample(1), out;
    blank();
    for (uint32_t i = STORE_BASE; i < 0xE0000u; i++) flash[i] = (uint8_t)(i * 31 + (i >> 8));
    for (int o = 0; o < STORE_OBJECTS; o++) assert(!store_load(&io, o, &out));
    blank();
    assert(store_save(&io, 1, &a) == 0);
    flash[STORE_BASE + 2 * 4096 + 20] ^= 1;       // one bit of the payload
    assert(!store_load(&io, 1, &out));
}
static void shorter_or_longer_payload_of_a_newer_version_loads_known_fields(void) {
    state_t a = sample(8), out;
    uint8_t longer[sizeof(state_t) + 40];
    blank();
    memcpy(longer, &a, sizeof a);
    memset(longer + sizeof a, 0x5A, 40);
    assert(store_write_record(&io, STORE_BASE + 3 * 2 * 4096, 0, 2, 7, longer, sizeof longer) == 0);
    assert(store_load(&io, 3, &out) && same(&out, &a));
    blank();
    assert(store_write_record(&io, STORE_BASE + 3 * 2 * 4096, 0, 2, 7, (const uint8_t *)&a, 13) == 0);    // selected, slot, one patch
    assert(store_load(&io, 3, &out));
    assert(out.selected == a.selected && !memcmp(out.patch[0], a.patch[0], 11));
    assert(out.patch[1][2] == 90);                // the rest: the default sound
}
static void writes_stay_in_the_store(void) {
    blank();
    state_t a = sample(1);
    for (int n = 0; n < 5; n++)
        for (int o = 0; o < STORE_OBJECTS; o++) assert(store_save(&io, o, &a) == 0);     // fk_* assert the bounds
}
static void bad_object_numbers_do_nothing(void) {
    state_t a = sample(1), out;
    blank();
    assert(store_save(&io, -1, &a) != 0 && store_save(&io, STORE_OBJECTS, &a) != 0);
    assert(!store_load(&io, -1, &out) && !store_load(&io, 99, &out));
    for (uint32_t i = 0; i < sizeof flash; i++) assert(flash[i] == 0xFF);
}
static void clamp_fixes_out_of_range(void) {
    state_t s;
    memset(&s, 0xFF, sizeof s);
    state_clamp(&s);
    assert(s.selected <= 5 && s.slot < STORE_OBJECTS);
    for (int l = 0; l < 8; l++) for (int i = 0; i < 3; i++) assert(s.lane[l][i] <= 127);
    assert(s.kit < 8 || s.kit == KIT_CUSTOM);
    for (int l = 0; l < 8; l++) assert(s.custom[l][0] <= 7 && s.custom[l][1] <= 7);
    s.kit = 200; state_clamp(&s); assert(s.kit == 0);
    s.kit = KIT_CUSTOM; state_clamp(&s); assert(s.kit == KIT_CUSTOM);          /* the custom kit is a kit */
    for (int l = 0; l < 8; l++) for (int i = 0; i < 5; i++) assert(s.shape[l][i] <= 127);
    for (int p = 0; p < 3; p++) {
        for (int i = 0; i < 11; i++) assert(s.patch[p][i] <= 127);
        assert(s.patch[p][4] <= 2);
    }
}
static void autosave_waits_for_quiet(void) {
    autosave_t a = {0, 0, 0};
    assert(!autosave_due(&a, 0, 0, 0, 100000));      // nothing changed
    assert(!autosave_due(&a, 1, 0, 0, 1000));
    assert(!autosave_due(&a, 0, 0, 0, 3999));
    assert(!autosave_due(&a, 1, 0, 0, 3999));        // another change: wait again
    assert(!autosave_due(&a, 0, 2, 0, 9000));        // notes sounding
    assert(autosave_due(&a, 0, 0, 0, 9001));
    assert(!autosave_due(&a, 0, 0, 0, 20000));       // once
}
// A save waits for silence: it must hold the sound as it was when asked, whatever happens meanwhile.
static void a_waiting_save_keeps_the_sound_it_was_asked_to_save(void) {
    pending_t q = {0};
    state_t live = sample(1), asked = live, out;
    assert(pending_take(&q, 0, &out) == 0);       // nothing asked
    pending_request(&q, 3, &live);
    live = sample(5);                             // another slot loaded, knobs turned
    assert(pending_take(&q, 2, &out) == 0 && q.slot == 3);     // still sounding: keeps waiting
    assert(pending_take(&q, 0, &out) == 3);
    asked.slot = 3;
    assert(same(&out, &asked));
    assert(q.slot == 0 && pending_take(&q, 0, &out) == 0);     // once
    pending_request(&q, 2, &live);
    live = sample(7);
    pending_request(&q, 4, &live);                // asked again before silence: the newer request
    assert(pending_take(&q, 0, &out) == 4 && out.patch[0][0] == live.patch[0][0]);
    pending_request(&q, 0, &live);                // not a slot
    pending_request(&q, 9, &live);
    assert(pending_take(&q, 0, &out) == 0);
}
// The slot view stays up for as long as there is something to say, not only while HOME is held.
static void slot_view_stays_while_saving_or_reporting(void) {
    assert(!slots_visible(0, 0, 0));
    assert(slots_visible(1, 0, 0));
    assert(slots_visible(0, 3, 0) && slots_visible(0, 0, 2));
}
// a save made before drums existed (40 bytes) loads with the drums at their defaults
static void version_1_save_loads_with_default_drums(void) {
    state_t a = sample(8), out;
    blank();
    assert(store_write_record(&io, STORE_BASE + 3 * 2 * 4096, 0, 1, 7, (const uint8_t *)&a, 40) == 0);
    assert(store_load(&io, 3, &out));
    assert(out.selected == a.selected && !memcmp(out.patch, a.patch, sizeof a.patch) && out.kit == 0);
    for (int l = 0; l < 8; l++) assert(out.lane[l][0] == 100 && out.lane[l][1] == 64 && out.lane[l][2] == 127);
}
static void version_2_keeps_kit_lanes_and_the_drum_part(void) {
    state_t a = sample(2), out;
    blank();
    a.selected = 5; a.kit = 2; a.lane[5][1] = 12; a.lane[7][2] = 33;
    assert(store_save(&io, 1, &a) == 0 && store_load(&io, 1, &out) && same(&a, &out));
}
// a save with drums but before their sweep, filter, drive, crunch and send (65 bytes) loads those at neutral
static void version_2_save_loads_with_neutral_shaping(void) {
    state_t a = sample(4), out;
    blank();
    assert(store_write_record(&io, STORE_BASE + 2 * 2 * 4096, 0, 2, 7, (const uint8_t *)&a, 65) == 0);
    assert(store_load(&io, 2, &out) && out.kit == a.kit && !memcmp(out.lane, a.lane, sizeof a.lane));
    for (int l = 0; l < 8; l++)
        assert(out.shape[l][0] == 64 && out.shape[l][1] == 64 && !out.shape[l][2] && !out.shape[l][3] && !out.shape[l][4]);
}
// ---- version 4 and the owner's sounds ----
static void version_3_save_loads_with_new_settings_at_defaults_and_marked_changed(void) {
    state_t a = sample(3), out;
    blank();
    assert(store_write_record(&io, STORE_BASE + 4 * 2 * 4096, 0, 3, 7, (const uint8_t *)&a, offsetof(state_t, ext)) == 0);
    assert(store_load(&io, 4, &out));
    assert(!memcmp(out.patch, a.patch, sizeof a.patch));
    for (int l = 0; l < 8; l++) assert(!memcmp(out.shape[l], a.shape[l], 4) && !out.shape[l][4]);   // the SEND was never heard
    for (int p = 0; p < 3; p++) {
        for (int i = 0; i < SP_STORED - 11; i++) assert(out.ext[p][i] == PARAMS[11 + i].def);
        assert(out.at[p] == 0 && out.changed[p] == 1 && out.has_edit[p] == 0);
    }
}
static void nothing_stored_starts_at_sound_one(void) {
    state_t s;
    state_defaults(&s);
    for (int p = 0; p < 3; p++) assert(s.at[p] == 1 && !s.changed[p] && !s.has_edit[p]);
    state_t t = s;
    state_clamp(&t);
    assert(same(&s, &t));                          /* the defaults are in range */
}
static void version_4_round_trips_edited_sounds(void) {
    state_t a = sample(6), out;
    blank();
    for (int p = 0; p < 3; p++) {
        a.at[p] = (uint8_t)(40 + p); a.changed[p] = 1; a.has_edit[p] = 1; a.base[p] = (uint8_t)(5 + p); a.edit_base[p] = 9;
        for (int i = 0; i < SP_STORED; i++) a.edit[p][i] = PARAMS[i].max;
        a.ext[p][SP_LFO_DEPTH - 11] = 99;
    }
    assert(store_save(&io, 5, &a) == 0 && store_load(&io, 5, &out) && same(&a, &out));
}
static void clamp_covers_new_fields(void) {
    state_t s;
    memset(&s, 0xFF, sizeof s);
    state_clamp(&s);
    for (int p = 0; p < 3; p++) {
        for (int i = 0; i < SP_STORED - 11; i++) assert(s.ext[p][i] >= PARAMS[11 + i].min && s.ext[p][i] <= PARAMS[11 + i].max);
        for (int i = 0; i < SP_STORED; i++) assert(s.edit[p][i] >= PARAMS[i].min && s.edit[p][i] <= PARAMS[i].max);
        assert(s.at[p] <= SOUND_FACTORY + SOUND_USER && s.changed[p] <= 1 && s.has_edit[p] <= 1);
        assert(s.base[p] < SOUND_FACTORY && s.edit_base[p] < SOUND_FACTORY);
    }
}
static void slot_load_keeps_the_current_edited_sounds(void) {
    state_t now = sample(1), slot = sample(2);
    for (int p = 0; p < 3; p++) {
        now.has_edit[p] = 1; now.edit[p][SP_CUTOFF] = (uint8_t)(20 + p); now.edit_base[p] = 3;
        slot.has_edit[p] = 0; slot.changed[p] = 1; slot.at[p] = 7;
    }
    state_from_slot(&slot, &now);
    for (int p = 0; p < 3; p++) {
        assert(slot.has_edit[p] && slot.edit[p][SP_CUTOFF] == 20 + p && slot.edit_base[p] == 3);
        assert(!slot.changed[p] && slot.at[p] == 7);
    }
}
static soundbank_t some_bank(int k) {
    soundbank_t b;
    memset(&b, 0, sizeof b);
    for (int n = k % 3; n < SOUND_USER; n += 3) {
        for (int i = 0; i < SP_STORED; i++) b.user[n].v[i] = PARAMS[i].def;
        b.user[n].v[SP_CUTOFF] = (uint8_t)((n + k) % 128);
        b.user[n].base = (uint8_t)(n % SOUND_FACTORY);
        b.user[n].used = 1;
    }
    return b;
}
static int empty_bank(const soundbank_t *b) { soundbank_t z; memset(&z, 0, sizeof z); return !memcmp(b, &z, sizeof z); }
static void bank_blank_or_foreign_is_empty(void) {
    soundbank_t out = some_bank(1);
    blank();
    assert(!bank_load(&io, &out) && empty_bank(&out));
    for (uint32_t i = SOUNDS_BASE; i < SOUNDS_BASE + 8192; i++) flash[i] = (uint8_t)(i * 37 + (i >> 7));
    out = some_bank(1);
    assert(!bank_load(&io, &out) && empty_bank(&out));
}
static void bank_round_trips(void) {
    soundbank_t a = some_bank(1), b = some_bank(2), out;
    blank();
    assert(bank_save(&io, &a) == 0 && bank_load(&io, &out) && !memcmp(&a, &out, sizeof a));
    assert(bank_save(&io, &b) == 0 && bank_load(&io, &out) && !memcmp(&b, &out, sizeof b));
}
static void bank_cut_at_any_byte_keeps_old_or_new(void) {
    soundbank_t a = some_bank(1), b = some_bank(2), c = some_bank(3), out;
    for (long cut = 0; cut < 4096 + 3200; cut += 7) {
        blank();
        assert(bank_save(&io, &a) == 0 && bank_save(&io, &b) == 0);
        budget = cut;
        const int rc = bank_save(&io, &c);
        budget = -1;
        assert(bank_load(&io, &out));
        assert(!memcmp(&out, &b, sizeof b) || !memcmp(&out, &c, sizeof c));
        assert(rc != 0 || !memcmp(&out, &c, sizeof c));
    }
}
static void bank_values_are_clamped(void) {
    soundbank_t a, out;
    blank();
    memset(&a, 0xFF, sizeof a);
    assert(bank_save(&io, &a) == 0 && bank_load(&io, &out));
    for (int n = 0; n < SOUND_USER; n++) {
        for (int i = 0; i < SP_STORED; i++) assert(out.user[n].v[i] >= PARAMS[i].min && out.user[n].v[i] <= PARAMS[i].max);
        assert(out.user[n].base < SOUND_FACTORY && out.user[n].used <= 1);
    }
}
static void bank_and_slots_do_not_overlap_and_stay_inside(void) {
    soundbank_t b = some_bank(1), out;
    state_t s = sample(1), back;
    blank();
    assert(SOUNDS_BASE + 2 * 4096 == STORE_BASE);
    assert(bank_save(&io, &b) == 0 && bank_save(&io, &b) == 0);
    for (int o = 0; o < STORE_OBJECTS; o++) assert(store_save(&io, o, &s) == 0 && store_save(&io, o, &s) == 0);
    assert(bank_load(&io, &out) && !memcmp(&out, &b, sizeof b) && store_load(&io, 0, &back) && same(&back, &s));
}
// ---- version 5: parts 5 and 6 ----
static void version_4_save_loads_with_new_parts_at_sound_one(void) {
    state_t a = sample(3), out;
    blank();
    assert(store_write_record(&io, STORE_BASE + 4 * 2 * 4096, 0, 4, 7, (const uint8_t *)&a, offsetof(state_t, v2)) == 0);
    assert(store_load(&io, 4, &out) && !memcmp(out.patch, a.patch, sizeof a.patch) && out.at[0] == a.at[0]);
    for (int p = 0; p < 2; p++) {
        assert(out.at2[p] == 1 && !out.changed2[p] && !out.has_edit2[p]);
        for (int i = 0; i < SP_STORED; i++) assert(out.v2[p][i] == PARAMS[i].def);
    }
}
static void version_4_drum_selection_stays_drums(void) {
    state_t a = sample(3), out;
    a.selected = 3;                                  /* drums, as every earlier version numbered them */
    blank();
    assert(store_write_record(&io, STORE_BASE + 4 * 2 * 4096, 0, 4, 7, (const uint8_t *)&a, offsetof(state_t, v2)) == 0);
    assert(store_load(&io, 4, &out) && out.selected == 5);
    a.selected = 3;                                  /* in a new record 3 is part 5 */
    assert(store_save(&io, 4, &a) == 0 && store_load(&io, 4, &out) && out.selected == 3);
}
static void version_5_round_trips(void) {
    state_t a = sample(6), out;
    blank();
    a.selected = 4; a.at2[0] = 20; a.at2[1] = 32; a.changed2[1] = 1; a.has_edit2[0] = 1; a.base2[0] = 7; a.edit_base2[0] = 9;
    a.edit2[0][SP_COLOR] = 3;
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out) && same(&a, &out));
}
static void new_fields_are_clamped(void) {
    state_t s;
    memset(&s, 0xFF, sizeof s);
    state_clamp(&s);
    assert(s.selected <= 5);
    for (int p = 0; p < 2; p++) {
        assert(s.at2[p] <= 32 && s.changed2[p] <= 1 && s.has_edit2[p] <= 1 && s.base2[p] < 16 && s.edit_base2[p] < 16);
        for (int i = 0; i < SP_STORED; i++) assert(s.v2[p][i] <= PARAMS[i].max && s.edit2[p][i] >= PARAMS[i].min);
    }
    state_t d;
    state_defaults(&d);
    for (int p = 0; p < 2; p++) assert(d.at2[p] == 1 && !d.changed2[p]);
}
static void slot_load_keeps_edited_sounds_of_new_parts(void) {
    state_t now = sample(1), slot = sample(2);
    for (int p = 0; p < 2; p++) { now.has_edit2[p] = 1; now.edit2[p][SP_CUTOFF] = (uint8_t)(30 + p); now.edit_base2[p] = 4; slot.changed2[p] = 1; }
    state_from_slot(&slot, &now);
    for (int p = 0; p < 2; p++)
        assert(slot.has_edit2[p] && slot.edit2[p][SP_CUTOFF] == 30 + p && slot.edit_base2[p] == 4 && !slot.changed2[p]);
}
static void old_bank_keeps_its_32_and_adds_empty_places(void) {
    soundbank_t a = some_bank(1), out;
    blank();
    assert(store_write_record(&io, SOUNDS_BASE, 0, 1, 3, (const uint8_t *)&a, sizeof a.user) == 0);   /* as saved today */
    memset(&out, 0x55, sizeof out);
    assert(bank_load(&io, &out) && !memcmp(out.user, a.user, sizeof a.user));
    for (int n = 0; n < 16; n++) assert(!out.wave[n].used && !out.byte[n].used);
}
static void bank_keeps_all_three_lists(void) {
    soundbank_t a = some_bank(2), out;
    for (int i = 0; i < SP_STORED; i++) a.wave[3].v[i] = a.byte[15].v[i] = PARAMS[i].def;
    a.wave[3].used = a.byte[15].used = 1; a.wave[3].base = 15; a.byte[15].base = 2;
    blank();
    assert(bank_save(&io, &a) == 0 && bank_load(&io, &out) && !memcmp(&a, &out, sizeof a));
}
// the firmware puts each part's settings and browsing into a record and takes them back with these two
static void every_part_goes_into_a_record_and_back(void) {
    state_t s;
    state_defaults(&s);
    for (int p = 0; p < 5; p++) {
        uint8_t v[SP_COUNT], w[SP_COUNT];
        browse_t b, c;
        for (int i = 0; i < SP_COUNT; i++) v[i] = param_clamp(i, p * 11 + i);
        sounds_start(&b); b.at = (uint8_t)(3 + p); b.changed = 1; b.has_edit = 1; b.base = (uint8_t)p;
        for (int i = 0; i < SP_STORED; i++) b.edit.v[i] = param_clamp(i, p + i);
        b.edit.base = (uint8_t)(p + 1); b.edit.used = 1;
        b.edit.shape = (uint8_t)(p < 3 ? p + 1 : 0);
        if (p >= 3) v[SP_SHAPE] = 0;                 /* parts 5 and 6 have no choice of shape */
        state_set_part(&s, p, v, &b);
        state_get_part(&s, p, w, &c);
        assert(!memcmp(v, w, SP_COUNT) && !memcmp(&b, &c, sizeof b));
    }
    state_t t = s;
    state_clamp(&t);
    assert(same(&s, &t));
    for (int p = 0; p < 5; p++) { uint8_t v[SP_COUNT]; browse_t b; state_get_part(&s, p, v, &b); assert(b.at == 3 + p); }
}
// The previous build reads only a bank of the old size. While parts 5 and 6 have no own sounds, keep writing that.
static void bank_stays_readable_by_the_previous_build_until_new_places_are_used(void) {
    soundbank_t a = some_bank(1), out;
    store_head_t h;
    blank();
    assert(bank_save(&io, &a) == 0 && store_current(&io, SOUNDS_BASE, &h) >= 0 && h.len == sizeof a.user);
    assert(bank_load(&io, &out) && !memcmp(&a, &out, sizeof a));
    a.byte[0].used = 1;
    for (int i = 0; i < SP_STORED; i++) a.byte[0].v[i] = PARAMS[i].def;
    assert(bank_save(&io, &a) == 0 && store_current(&io, SOUNDS_BASE, &h) >= 0 && h.len == sizeof a);
    assert(bank_load(&io, &out) && !memcmp(&a, &out, sizeof a));
}
// where today's saved data lies: none of it may move
static void stored_layout_did_not_move(void) {
    assert(offsetof(state_t, ext) == 105 && offsetof(state_t, at) == 135 && offsetof(state_t, edit) == 147);
    assert(offsetof(state_t, v2) == 213 && offsetof(state_t, edit_base2) == 305);
    assert(sizeof(sound_t) == 48 && offsetof(sound_t, base) == 21 && offsetof(sound_t, used) == 22);
    assert(sizeof(soundbank_t) == 3072);
}
// ---- version 6: the shape ----
static void version_5_record_loads_as_analog(void) {
    state_t a = sample(3), out;
    blank();
    assert(sizeof(state_t) > 307);
    assert(store_write_record(&io, STORE_BASE + 4 * 2 * 4096, 0, 5, 7, (const uint8_t *)&a, 307) == 0);   /* today's size */
    assert(store_load(&io, 4, &out) && !memcmp(out.patch, a.patch, sizeof a.patch) && !memcmp(out.v2, a.v2, sizeof a.v2));
    for (int p = 0; p < 3; p++) assert(out.shape3[p] == 0 && out.edit_shape[p] == 0);
}
static void shapes_round_trip_and_are_clamped(void) {
    state_t a = sample(6), out;
    blank();
    for (int p = 0; p < 3; p++) { a.shape3[p] = (uint8_t)(3 + p); a.edit_shape[p] = (uint8_t)(5 - p); }
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out) && same(&a, &out));
    memset(&a, 0xFF, sizeof a);
    state_clamp(&a);
    for (int p = 0; p < 3; p++) assert(a.shape3[p] <= 5 && a.edit_shape[p] <= 5);
}
static void own_sounds_keep_their_shape(void) {
    soundbank_t a = some_bank(1), out;
    a.user[1].used = 1; a.user[1].shape = 4;
    for (int i = 0; i < SP_STORED; i++) a.user[1].v[i] = PARAMS[i].def;
    blank();
    assert(bank_save(&io, &a) == 0 && bank_load(&io, &out) && out.user[1].shape == 4);
    a.user[1].shape = 200;
    assert(bank_save(&io, &a) == 0 && bank_load(&io, &out) && out.user[1].shape == 5);
}
static void key_and_scale_are_stored(void) {
    state_t a = sample(2), out;
    blank();
    assert(store_write_record(&io, STORE_BASE + 4 * 2 * 4096, 0, 5, 7, (const uint8_t *)&a, 307) == 0);
    assert(store_load(&io, 4, &out) && !out.key && !out.scale && !out.mode);         /* before there were scales */
    a.key = 7; a.scale = 11; a.mode = 1;
    assert(store_save(&io, 3, &a) == 0 && store_load(&io, 3, &out) && same(&a, &out));
    a.key = 12; a.scale = 12; a.mode = 2;
    state_clamp(&a);
    assert(a.key == 0 && a.scale == 0 && a.mode == 0);
    state_t now = sample(1), slot = sample(2);
    slot.key = 4; slot.scale = 2; now.key = 9;
    state_from_slot(&slot, &now);
    assert(slot.key == 4 && slot.scale == 2);                                        /* a set brings its own */
}
// ---- version 7: sends, effects, tempo ----
static void version_7_layout(void) {
    assert(offsetof(state_t, send) == 316 && sizeof(sound_t) == 48 && offsetof(sound_t, used) == 22);
    assert(offsetof(sound_t, send) == 24 && sizeof(soundbank_t) == 3072);
}
static void version_7_defaults(void) {
    state_t s;
    state_defaults(&s);
    for (int p = 0; p < 5; p++) for (int i = 0; i < 3; i++) assert(!s.send[p][i] && !s.edit_send[p][i]);
    assert(!memcmp(s.fx, FX_DEFAULT, FX_COUNT) && s.bpm == 120);
}
static void version_6_record_loads_dry(void) {
    state_t a = sample(3), out;
    blank();
    for (int l = 0; l < 8; l++) a.shape[l][4] = 90;                     /* SEND turned while it did nothing */
    a.send[0][0] = 100; a.fx[FX_FEEDBACK] = 100; a.bpm = 200;            /* past a version 6 record's end */
    assert(store_write_record(&io, STORE_BASE + 4 * 2 * 4096, 0, 6, 7, (const uint8_t *)&a, 316) == 0);
    assert(store_load(&io, 4, &out) && out.shape[2][3] == a.shape[2][3]);
    for (int l = 0; l < 8; l++) assert(out.shape[l][4] == 0);
    for (int p = 0; p < 5; p++) for (int i = 0; i < 3; i++) assert(!out.send[p][i]);
    assert(!memcmp(out.fx, FX_DEFAULT, FX_COUNT) && out.bpm == 120);
}
static void version_7_keeps_what_was_set(void) {
    state_t a = sample(2), out;
    blank();
    a.shape[3][4] = 90; a.send[4][2] = 7; a.fx[FX_TIME] = 2; a.fx[FX_DRUM_CHORUS] = 55; a.bpm = 133;
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out) && same(&a, &out) && out.shape[3][4] == 90);
}
static void sends_go_into_a_record_and_back(void) {
    state_t s;
    state_defaults(&s);
    for (int p = 0; p < 5; p++) {
        uint8_t v[SP_COUNT], w[SP_COUNT];
        browse_t b, c;
        for (int i = 0; i < SP_COUNT; i++) v[i] = PARAMS[i].def;
        v[SP_SEND_DELAY] = (uint8_t)(10 + p); v[SP_SEND_REVERB] = (uint8_t)(20 + p); v[SP_SEND_CHORUS] = (uint8_t)(30 + p);
        sounds_start(&b); b.has_edit = 1; b.edit.used = 1;
        for (int i = 0; i < SP_STORED; i++) b.edit.v[i] = PARAMS[i].def;
        for (int i = 0; i < 3; i++) b.edit.send[i] = (uint8_t)(40 + p + i);
        state_set_part(&s, p, v, &b);
        state_get_part(&s, p, w, &c);
        assert(!memcmp(v, w, SP_COUNT) && !memcmp(&b, &c, sizeof b));
    }
}
static void slot_load_keeps_edited_sends(void) {
    state_t now = sample(1), slot = sample(2);
    now.edit_send[1][2] = 77; now.edit_send[4][0] = 66; slot.edit_send[1][2] = 1; slot.send[1][2] = 9; slot.bpm = 99;
    state_from_slot(&slot, &now);
    assert(slot.edit_send[1][2] == 77 && slot.edit_send[4][0] == 66 && slot.send[1][2] == 9 && slot.bpm == 99);
}
static void effects_are_clamped(void) {
    state_t s;
    memset(&s, 0xFF, sizeof s);
    state_clamp(&s);
    for (int p = 0; p < 5; p++) for (int i = 0; i < 3; i++) assert(s.send[p][i] <= 127 && s.edit_send[p][i] <= 127);
    for (int i = 0; i < FX_COUNT; i++) assert(s.fx[i] <= FX_MAX[i]);
    assert(s.bpm == 240);
    s.bpm = 0;
    state_clamp(&s);
    assert(s.bpm == 40);
    soundbank_t a = some_bank(1), out;
    a.user[1].used = 1; a.user[1].send[2] = 200;
    for (int i = 0; i < SP_STORED; i++) a.user[1].v[i] = PARAMS[i].def;
    blank();
    assert(bank_save(&io, &a) == 0 && bank_load(&io, &out) && out.user[1].send[2] == 127);
}

// echoes hold the autosave back, but only for 15 s without notes: a delay that feeds itself must not hold it for good
static void autosave_gives_the_echoes_fifteen_seconds(void) {
    autosave_t a = {0, 0, 0};
    assert(!autosave_due(&a, 1, 0, 1, 100000));
    assert(!autosave_due(&a, 0, 0, 1, 114999));
    assert(autosave_due(&a, 0, 0, 1, 115000));                      // still echoing: written anyway
    assert(!autosave_due(&a, 1, 0, 1, 200000));
    assert(autosave_due(&a, 0, 0, 0, 204000));                      // they died: written as usual
    assert(!autosave_due(&a, 1, 0, 1, 300000));
    assert(!autosave_due(&a, 0, 1, 1, 310000));                     // a note: the 15 s start again
    assert(!autosave_due(&a, 0, 0, 1, 324999));
    assert(autosave_due(&a, 0, 0, 1, 325000));
    assert(!autosave_due(&a, 1, 3, 1, 400000));                     // notes held for a minute: never meanwhile
    assert(!autosave_due(&a, 0, 3, 1, 460000));
}
// a SAVE press waits for notes always, for echoes only if asked to
static void a_save_waits_as_set(void) {
    assert(!save_held(0, 0, 0) && !save_held(0, 0, 1));
    assert(save_held(2, 0, 0) && save_held(2, 1, 1));
    assert(!save_held(0, 1, 0) && save_held(0, 1, 1));
}
static void the_wait_setting_is_stored_and_stays_over_a_set_load(void) {
    state_t a = sample(2), out, d;
    state_defaults(&d);
    assert(d.save_wait == 0);
    blank();
    a.save_wait = 1;
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out) && out.save_wait == 1);
    assert(store_write_record(&io, STORE_BASE + 4 * 2 * 4096, 0, 7, 7, (const uint8_t *)&a, offsetof(state_t, save_wait)) == 0);
    assert(store_load(&io, 4, &out) && out.save_wait == 0 && out.bpm == a.bpm);     // saved before the setting
    a.save_wait = 9;
    state_clamp(&a);
    assert(a.save_wait == 1);
    state_t now = sample(1), slot = sample(2);
    now.save_wait = 1;
    state_from_slot(&slot, &now);
    assert(slot.save_wait == 1);                                    // the instrument's habit, not the set's
}

// ---- clearing and starting over ----
static void init_set_is_the_first_power_on(void) {
    static soundbank_t bank;
    state_t cur = sample(4), s;
    cur.selected = 1; cur.save_wait = 1; cur.slot = 5; cur.key = 7; cur.scale = 3; cur.mode = 1; cur.bpm = 200;
    cur.fx[FX_FEEDBACK] = 120; cur.kit = 2; cur.edit[1][SP_CUTOFF] = 9; cur.has_edit[1] = 1; cur.edit_send[4][1] = 55;
    cur.has_edit2[1] = 1; cur.edit2[1][SP_CUTOFF] = 12; cur.edit_shape[1] = 3;
    state_init(&s, &cur, &bank);
    assert(s.selected == 1 && s.save_wait == 1 && s.slot == 0 && !s.key && !s.scale && !s.mode && s.bpm == 120 && !s.kit);
    assert(!memcmp(s.fx, FX_DEFAULT, FX_COUNT));
    for (int p = 0; p < 5; p++) {
        uint8_t v[SP_COUNT];
        browse_t b, was;
        uint8_t w[SP_COUNT];
        const soundlist_t list = sound_list(&bank, p);
        state_get_part(&s, p, v, &b);
        state_get_part(&cur, p, w, &was);
        for (int i = 0; i < SP_COUNT; i++) assert(v[i] == list.factory[0][i] || (i == SP_SHAPE && p >= 3));
        assert(b.at == 1 && !b.changed && b.base == 0 && b.has_edit == was.has_edit);
        if (was.has_edit) assert(!memcmp(&b.edit, &was.edit, sizeof b.edit));
    }
    for (int l = 0; l < 8; l++)
        assert(s.lane[l][0] == 100 && s.lane[l][1] == 64 && s.lane[l][2] == 127 && s.shape[l][0] == 64
               && s.shape[l][1] == 64 && !s.shape[l][2] && !s.shape[l][3] && !s.shape[l][4]);
    state_t t = s;
    state_clamp(&t);
    assert(same(&s, &t));
}
static void init_drums_keeps_the_kit_and_the_rest(void) {
    state_t s = sample(3), was;
    s.kit = 2; s.fx[FX_DRUM_REVERB] = 90; s.fx[FX_DRUM_CHORUS] = 80; s.fx[FX_FEEDBACK] = 99;
    was = s;
    state_init_drums(&s);
    assert(s.kit == 2 && !s.fx[FX_DRUM_REVERB] && !s.fx[FX_DRUM_CHORUS] && s.fx[FX_FEEDBACK] == 99);
    for (int l = 0; l < 8; l++)
        assert(s.lane[l][0] == 100 && s.lane[l][2] == 127 && s.shape[l][0] == 64 && !s.shape[l][4]);
    assert(!memcmp(s.patch, was.patch, sizeof s.patch) && s.selected == was.selected);
}
static void clear_a_set(void) {
    state_t a = sample(2), b = sample(3), out;
    blank();
    assert(store_save(&io, 2, &a) == 0 && store_save(&io, 2, &b) == 0 && store_save(&io, 3, &a) == 0);
    assert(store_clear(&io, 2) == 0 && !store_load(&io, 2, &out) && store_load(&io, 3, &out));
    assert(store_clear(&io, 2) == 0);                       // twice is fine
    assert(store_clear(&io, 0) != 0 && store_clear(&io, 9) != 0 && store_load(&io, 3, &out));
}
// the power fails during a clear: the set as it was, or nothing, never the version before
static void clear_cut_at_any_byte(void) {
    state_t a = sample(2), b = sample(3), out;
    for (long cut = 0; cut <= 8300; cut += 7) {
        blank();
        assert(store_save(&io, 4, &a) == 0 && store_save(&io, 4, &b) == 0);
        budget = cut;
        store_clear(&io, 4);
        budget = -1;
        if (store_load(&io, 4, &out)) assert(same(&out, &b));
    }
}
static void a_waiting_write_blocks_other_slots(void) {
    static pending_t q;
    state_t s = sample(1), out;
    assert(!pending_blocks(&q, 3) && !pending_blocks(&q, 4));
    pending_request(&q, 3, &s);
    assert(!q.clear && !pending_blocks(&q, 3) && pending_blocks(&q, 4));
    pending_clear_request(&q, 3);
    assert(q.clear && q.slot == 3);
    assert(pending_take(&q, 1, &out) == 0 && pending_take(&q, 0, &out) == 3 && q.clear && !pending_blocks(&q, 4));
    pending_request(&q, 5, &s);
    assert(!q.clear);
    pending_clear_request(&q, 0); pending_clear_request(&q, 9);
    assert(q.slot == 5);
}

// a write that undo puts back is not a save by the owner: it must not change which set is in use
static void a_restoring_write_does_not_become_the_set_in_use(void) {
    static pending_t q;
    static state_t s, out;
    s = sample(1);
    pending_request(&q, 3, &s);
    assert(pending_take(&q, 0, &out) == 3 && pending_makes_current(&q));
    pending_restore_request(&q, 4, &s);
    assert(!q.clear && pending_blocks(&q, 3) && pending_take(&q, 0, &out) == 4 && !pending_makes_current(&q));
    assert(out.slot == 4);
    pending_restore_request(&q, 5, 0);
    assert(q.clear && q.slot == 5 && !pending_makes_current(&q));
    pending_clear_request(&q, 5);
    assert(!pending_makes_current(&q));
    pending_request(&q, 6, &s);
    assert(pending_makes_current(&q));
}

static void version_7_records_load_with_snap_and_clock(void) {
    blank();
    state_t a = sample(2), out;
    a.save_wait = 1;
    assert(store_write_record(&io, STORE_BASE + 3 * 2 * 4096, 0, 7, 7, (const uint8_t *)&a, offsetof(state_t, rec_free)) == 0);
    assert(store_load(&io, 3, &out) && out.rec_free == 0 && out.seq_sync == SYNC_CLOCK && out.save_wait == 1);
}
static void state_record_carries_record_mode_and_sync(void) {
    blank();
    state_t a = sample(1), out;
    a.rec_free = 1; a.seq_sync = SYNC_START;
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out) && out.rec_free == 1 && out.seq_sync == SYNC_START);
    a.rec_free = 3;
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out) && out.rec_free == 3);
    a.rec_free = 9; a.seq_sync = 77;                              // junk is brought into range
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out) && out.rec_free == 0 && out.seq_sync == SYNC_CLOCK);
}
static void version_8_records_load_with_every_arp_off(void) {
    blank();
    state_t a = sample(2), out;
    assert(store_write_record(&io, STORE_BASE + 3 * 2 * 4096, 0, 8, 7, (const uint8_t *)&a, offsetof(state_t, arp)) == 0);
    assert(store_load(&io, 3, &out));
    for (int p = 0; p < 5; p++) {
        arp_set_t d; arp_set_defaults(&d);
        assert(out.arp[p][0] == AM_OFF && !memcmp(out.arp[p], &d, sizeof d));
    }
}
static void arp_settings_round_trip_and_junk_is_clamped(void) {
    blank();
    state_t a = sample(1), out;
    for (int p = 0; p < 5; p++) { arp_set_t s = {(uint8_t)(1 + p), (uint8_t)p, (uint8_t)(1 + p % 4), (uint8_t)(10 + p), (uint8_t)(50 + p), (uint8_t)(90 + p), (uint8_t)(5 * p), (uint8_t)(p & 1), (uint8_t)(p + 1)}; memcpy(a.arp[p], &s, sizeof s); }
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out) && !memcmp(a.arp, out.arp, sizeof a.arp));
    memset(a.arp, 255, sizeof a.arp);
    assert(store_save(&io, 2, &a) == 0 && store_load(&io, 2, &out));
    for (int p = 0; p < 5; p++) { arp_set_t s; memcpy(&s, out.arp[p], sizeof s); arp_set_t c = s; arp_set_clamp(&c); assert(!memcmp(&s, &c, sizeof s) && s.mode == AM_ORDER); }
}
static void from_slot_takes_the_sets_arp_and_init_resets_it(void) {
    state_t set = sample(1), cur = sample(2), loaded = set;
    memset(set.arp, 0, sizeof set.arp); set.arp[1][0] = AM_UP; set.arp[1][1] = AL_QUARTER;
    memset(cur.arp, 0, sizeof cur.arp); cur.arp[3][0] = AM_DOWN;
    loaded = set;
    state_from_slot(&loaded, &cur);
    assert(loaded.arp[1][0] == AM_UP && loaded.arp[3][0] == AM_OFF);          // the set's arp, not the current one's
    soundbank_t bank; memset(&bank, 0, sizeof bank);
    state_t init;
    state_init(&init, &cur, &bank);
    for (int p = 0; p < 5; p++) assert(init.arp[p][0] == AM_OFF && init.arp[p][1] == AL_SIXTEENTH);
}
// the SAVE menu says WAIT: STILL SAVING when what you would do collides with a write that waits
enum { M_SOUND, M_SET, M_PATTERN };
static void the_menu_says_wait_only_when_a_waiting_write_is_in_the_way(void) {
    enum { SAVE, LOAD, CLEAR, INIT };
    for (int a = SAVE; a <= INIT; a++) {                                      // a sound: never
        assert(!menu_blocked(M_SOUND, a, 3, 5, 7));
        assert(!menu_blocked(M_SET, a, 2, 0, 0) && !menu_blocked(M_PATTERN, a, 2, 0, 0));        // nothing waits: free
    }
    assert(menu_blocked(M_SET, SAVE, 2, 5, 0) && menu_blocked(M_SET, CLEAR, 2, 5, 0) && menu_blocked(M_SET, LOAD, 2, 5, 0));   // set 5 waits, this is set 3
    assert(!menu_blocked(M_SET, SAVE, 4, 5, 0) && !menu_blocked(M_SET, CLEAR, 4, 5, 0));      // the same set (place 4 is set 5): saves again
    assert(menu_blocked(M_SET, LOAD, 4, 5, 0));                                // but its content is not written yet: no load
    assert(!menu_blocked(M_SET, INIT, 2, 5, 0));                              // INIT touches nothing
    assert(menu_blocked(M_PATTERN, SAVE, 2, 0, 9) && !menu_blocked(M_PATTERN, SAVE, 8, 0, 9) && !menu_blocked(M_PATTERN, INIT, 2, 0, 9));
    assert(!menu_blocked(M_SET, SAVE, 2, 0, 9) && !menu_blocked(M_PATTERN, SAVE, 2, 5, 0));   // a set's wait is not a bank's
}
int main(void) {
    the_menu_says_wait_only_when_a_waiting_write_is_in_the_way();
    version_8_records_load_with_every_arp_off();
    arp_settings_round_trip_and_junk_is_clamped();
    from_slot_takes_the_sets_arp_and_init_resets_it();
    version_7_records_load_with_snap_and_clock();
    state_record_carries_record_mode_and_sync();
    a_restoring_write_does_not_become_the_set_in_use();
    init_set_is_the_first_power_on();
    init_drums_keeps_the_kit_and_the_rest();
    clear_a_set();
    clear_cut_at_any_byte();
    a_waiting_write_blocks_other_slots();
    autosave_gives_the_echoes_fifteen_seconds();
    a_save_waits_as_set();
    the_wait_setting_is_stored_and_stays_over_a_set_load();
    version_7_layout();
    version_7_defaults();
    version_6_record_loads_dry();
    version_7_keeps_what_was_set();
    sends_go_into_a_record_and_back();
    slot_load_keeps_edited_sends();
    effects_are_clamped();
    key_and_scale_are_stored();
    version_5_record_loads_as_analog();
    shapes_round_trip_and_are_clamped();
    own_sounds_keep_their_shape();
    stored_layout_did_not_move();
    bank_stays_readable_by_the_previous_build_until_new_places_are_used();
    every_part_goes_into_a_record_and_back();
    version_4_save_loads_with_new_parts_at_sound_one();
    version_4_drum_selection_stays_drums();
    version_5_round_trips();
    new_fields_are_clamped();
    slot_load_keeps_edited_sounds_of_new_parts();
    old_bank_keeps_its_32_and_adds_empty_places();
    bank_keeps_all_three_lists();
    version_3_save_loads_with_new_settings_at_defaults_and_marked_changed();
    nothing_stored_starts_at_sound_one();
    version_4_round_trips_edited_sounds();
    clamp_covers_new_fields();
    slot_load_keeps_the_current_edited_sounds();
    bank_blank_or_foreign_is_empty();
    bank_round_trips();
    bank_cut_at_any_byte_keeps_old_or_new();
    bank_values_are_clamped();
    bank_and_slots_do_not_overlap_and_stay_inside();
    version_2_save_loads_with_neutral_shaping();
    version_1_save_loads_with_default_drums();
    version_2_keeps_kit_lanes_and_the_drum_part();
    a_waiting_save_keeps_the_sound_it_was_asked_to_save();
    slot_view_stays_while_saving_or_reporting();
    blank_flash_is_empty();
    save_then_load_round_trips();
    second_save_uses_the_other_copy_and_wins();
    cut_at_any_byte_keeps_the_previous_copy();
    damaged_or_foreign_data_is_empty();
    shorter_or_longer_payload_of_a_newer_version_loads_known_fields();
    writes_stay_in_the_store();
    bad_object_numbers_do_nothing();
    clamp_fixes_out_of_range();
    autosave_waits_for_quiet();
    puts("store: ok");
    return 0;
}
