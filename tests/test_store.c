// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/store.h"

// A fake 1 MiB flash: erase sets 0xFF, programming only clears bits, and the power can fail after `budget` bytes.
static uint8_t flash[0x100000];
static long budget = -1;                          // bytes that may still change; -1 = no limit
static int fk_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst, flash + off, n); return 0; }
static void inside(uint32_t off, uint32_t n) { assert(off >= STORE_BASE && off + n <= 0xE0000u); }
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
    assert(store_write_record(&io, 3, 0, 2, 7, longer, sizeof longer) == 0);
    assert(store_load(&io, 3, &out) && same(&out, &a));
    blank();
    assert(store_write_record(&io, 3, 0, 2, 7, (const uint8_t *)&a, 13) == 0);    // selected, slot, one patch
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
    assert(s.selected < 4 && s.slot < STORE_OBJECTS);
    for (int l = 0; l < 8; l++) for (int i = 0; i < 3; i++) assert(s.lane[l][i] <= 127);
    assert(s.kit < 8);
    for (int l = 0; l < 8; l++) for (int i = 0; i < 5; i++) assert(s.shape[l][i] <= 127);
    for (int p = 0; p < 3; p++) {
        for (int i = 0; i < 11; i++) assert(s.patch[p][i] <= 127);
        assert(s.patch[p][4] <= 2);
    }
}
static void autosave_waits_for_quiet(void) {
    autosave_t a = {0, 0};
    assert(!autosave_due(&a, 0, 0, 100000));      // nothing changed
    assert(!autosave_due(&a, 1, 0, 1000));
    assert(!autosave_due(&a, 0, 0, 3999));
    assert(!autosave_due(&a, 1, 0, 3999));        // another change: wait again
    assert(!autosave_due(&a, 0, 2, 9000));        // notes sounding
    assert(autosave_due(&a, 0, 0, 9001));
    assert(!autosave_due(&a, 0, 0, 20000));       // once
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
    assert(!slots_visible(0, 0, 0, 0));
    assert(slots_visible(1, 0, 0, 0) && slots_visible(0, 1, 0, 0));
    assert(slots_visible(0, 0, 3, 0) && slots_visible(0, 0, 0, 2));
}
// a save made before drums existed (40 bytes) loads with the drums at their defaults
static void version_1_save_loads_with_default_drums(void) {
    state_t a = sample(8), out;
    blank();
    assert(store_write_record(&io, 3, 0, 1, 7, (const uint8_t *)&a, 40) == 0);
    assert(store_load(&io, 3, &out));
    assert(out.selected == a.selected && !memcmp(out.patch, a.patch, sizeof a.patch) && out.kit == 0);
    for (int l = 0; l < 8; l++) assert(out.lane[l][0] == 100 && out.lane[l][1] == 64 && out.lane[l][2] == 127);
}
static void version_2_keeps_kit_lanes_and_the_drum_part(void) {
    state_t a = sample(2), out;
    blank();
    a.selected = 3; a.kit = 2; a.lane[5][1] = 12; a.lane[7][2] = 33;
    assert(store_save(&io, 1, &a) == 0 && store_load(&io, 1, &out) && same(&a, &out));
}
// a save with drums but before their sweep, filter, drive, crunch and send (65 bytes) loads those at neutral
static void version_2_save_loads_with_neutral_shaping(void) {
    state_t a = sample(4), out;
    blank();
    assert(store_write_record(&io, 2, 0, 2, 7, (const uint8_t *)&a, 65) == 0);
    assert(store_load(&io, 2, &out) && out.kit == a.kit && !memcmp(out.lane, a.lane, sizeof a.lane));
    for (int l = 0; l < 8; l++)
        assert(out.shape[l][0] == 64 && out.shape[l][1] == 64 && !out.shape[l][2] && !out.shape[l][3] && !out.shape[l][4]);
}
int main(void) {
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
