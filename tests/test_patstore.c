// SPDX-License-Identifier: GPL-3.0-or-later
// Packed patterns in flash: the current one in two alternating sectors, each set and bank place in one.
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/store.h"
#include "../firmware/upload.h"
#include "../firmware/patpack.h"
#include "../firmware/patstore.h"

static uint8_t flash[0x100000];
static long budget = -1;
static long h_ops_left = -1;                      // whole erase or program operations that may still complete; -1 no limit
static int fk_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst, flash + off, n); return 0; }
static int fk_op(void) { if (h_ops_left == 0) return -1; if (h_ops_left > 0) h_ops_left--; return 0; }
static int fk_erase(uint32_t off) {
    if (fk_op()) return -1;
    assert(!(off & 4095u) && off >= PAT_BASE && off + 4096 <= PAT_END);       // only the pattern area
    for (uint32_t i = 0; i < 4096; i++) { if (budget == 0) return -1; if (budget > 0) budget--; flash[off + i] = 0xFF; }
    return 0;
}
static int fk_prog(uint32_t off, const void *src, uint32_t n) {
    if (fk_op()) return -1;
    assert(off >= PAT_BASE && off + n <= PAT_END);
    for (uint32_t i = 0; i < n; i++) { if (budget == 0) return -1; if (budget > 0) budget--; flash[off + i] &= ((const uint8_t *)src)[i]; }
    return 0;
}
static const flash_io_t io = {fk_read, fk_erase, fk_prog};
static void blank(void) { memset(flash, 0xFF, sizeof flash); budget = -1; }
static void fill(uint8_t *b, int n, int k) { for (int i = 0; i < n; i++) b[i] = (uint8_t)(i * 7 + k); }

static void the_layout_fits_between_the_kit_and_the_sounds(void) {
    assert(UPLOAD_BASE + UPLOAD_ROOM == PAT_BASE && PAT_END == SOUNDS_BASE);
    assert((PAT_END - PAT_BASE) / 4096 >= 26);
}
static void write_then_read_every_slot(void) {
    blank();
    uint8_t in[PAT_PAYLOAD], out[PAT_PAYLOAD + 16];
    for (int slot = 0; slot < PAT_SLOTS; slot++) { fill(in, 100 + slot, slot); assert(pat_write(&io, slot, in, 100 + slot) == 0); }
    for (int slot = 0; slot < PAT_SLOTS; slot++) {
        fill(in, 100 + slot, slot);
        assert(pat_read(&io, slot, out, sizeof out) == 100 + slot && !memcmp(in, out, 100 + slot));
    }
    fill(in, PAT_PAYLOAD, 3); assert(pat_write(&io, 5, in, PAT_PAYLOAD) == 0);       // the largest
    assert(pat_read(&io, 5, out, sizeof out) == PAT_PAYLOAD);
    assert(pat_write(&io, 5, in, PAT_PAYLOAD + 1) != 0 && pat_write(&io, 5, in, 0) != 0);
}
static void slots_do_not_touch_each_other_or_what_lies_around(void) {
    blank();
    uint8_t in[200], out[300];
    memset(flash, 0x5A, PAT_BASE); memset(flash + PAT_END, 0x5A, sizeof flash - PAT_END);
    fill(in, 200, 1);
    assert(pat_write(&io, 9, in, 200) == 0);
    for (int s = 0; s < PAT_SLOTS; s++) if (s != 9) assert(pat_read(&io, s, out, sizeof out) == 0);
    for (uint32_t i = 0; i < PAT_BASE; i++) assert(flash[i] == 0x5A);
    for (uint32_t i = PAT_END; i < sizeof flash; i++) assert(flash[i] == 0x5A);
}
static void power_cut_in_the_current_pattern_keeps_the_older_copy(void) {
    uint8_t a[300], b[300], out[400];
    fill(a, 300, 1); fill(b, 250, 2);
    for (long cut = 0; cut < 4096 + 400; cut += 7) {
        blank();
        assert(pat_write(&io, PAT_CURRENT, a, 300) == 0);
        budget = cut;
        pat_write(&io, PAT_CURRENT, b, 250);
        budget = -1;
        const int n = pat_read(&io, PAT_CURRENT, out, sizeof out);
        assert((n == 300 && !memcmp(out, a, 300)) || (n == 250 && !memcmp(out, b, 250)));     // never a mix, never nothing
    }
}
static void power_cut_in_a_set_or_bank_slot_reads_as_empty_never_wrong(void) {
    uint8_t a[300], b[300], out[400];
    fill(a, 300, 1); fill(b, 250, 2);
    for (long cut = 0; cut < 4096 + 400; cut += 5) {
        blank();
        assert(pat_write(&io, 12, a, 300) == 0);
        budget = cut;
        pat_write(&io, 12, b, 250);
        budget = -1;
        const int n = pat_read(&io, 12, out, sizeof out);
        assert(n == 0 || (n == 250 && !memcmp(out, b, 250)) || (n == 300 && !memcmp(out, a, 300)));
        assert(pat_read(&io, 11, out, sizeof out) == 0 && pat_read(&io, 13, out, sizeof out) == 0);
    }
}
static void a_flipped_bit_reads_as_empty(void) {
    uint8_t a[300], out[400];
    for (int slot = 0; slot < 2; slot++) {
        for (uint32_t byte = 0; byte < 16 + 300; byte += 11) {
            blank(); fill(a, 300, 4);
            assert(pat_write(&io, slot == 0 ? PAT_CURRENT : 3, a, 300) == 0);
            const int idx = slot == 0 ? 0 : 4;
            flash[PAT_BASE + (uint32_t)idx * 4096 + byte] ^= 0x10;
            assert(pat_read(&io, slot == 0 ? PAT_CURRENT : 3, out, sizeof out) == 0);
        }
    }
}
static void clear_empties_one_slot(void) {
    blank();
    uint8_t a[50], out[60]; fill(a, 50, 1);
    assert(pat_write(&io, 0, a, 50) == 0 && pat_write(&io, 0, a, 50) == 0 && pat_write(&io, 4, a, 50) == 0 && pat_write(&io, 20, a, 50) == 0);
    assert(pat_clear(&io, 0) == 0 && pat_read(&io, 0, out, sizeof out) == 0);       // both copies
    assert(pat_clear(&io, 4) == 0 && pat_read(&io, 4, out, sizeof out) == 0 && pat_read(&io, 20, out, sizeof out) == 50);
}
static void out_of_range_slots_are_refused(void) {
    uint8_t a[10] = {0}, out[20];
    blank();
    assert(pat_write(&io, -1, a, 10) != 0 && pat_write(&io, PAT_SLOTS, a, 10) != 0);
    assert(pat_read(&io, -1, out, sizeof out) == 0 && pat_read(&io, PAT_SLOTS, out, sizeof out) == 0 && pat_clear(&io, 99) != 0);
    assert(pat_read(&io, 1, 0, 0) == 0);
    fill(a, 10, 1); assert(pat_write(&io, 1, a, 10) == 0 && pat_read(&io, 1, out, 5) == 0);       // the buffer is too small: nothing cut
}
static uint8_t heal_buf[PAT_PAYLOAD];
// the old pattern or the new one, never neither, once the store has been healed (at every boot)
static void a_power_cut_in_a_set_write_keeps_the_old_or_the_new_after_healing(void) {
    uint8_t a[300], b[300], out[400];
    fill(a, 300, 1); fill(b, 250, 2);
    int cuts_that_mattered = 0;
    for (long cut = 0; cut < 12; cut++) {
        blank();
        assert(pat_write(&io, 5, a, 300) == 0);
        budget = -1;
        h_ops_left = cut;
        pat_write(&io, 5, b, 250);
        h_ops_left = -1;
        pat_heal(&io, heal_buf);
        const int n = pat_read(&io, 5, out, sizeof out);
        assert((n == 300 && !memcmp(out, a, 300)) || (n == 250 && !memcmp(out, b, 250)));
        cuts_that_mattered += n == 300;
        assert(pat_read(&io, 4, out, sizeof out) == 0 && pat_read(&io, 6, out, sizeof out) == 0);       // nothing leaked into a neighbour
    }
    assert(cuts_that_mattered > 0);                                              // some cuts did leave the old one
}
static void healing_a_clean_store_changes_nothing_and_clear_removes_the_journal_copy(void) {
    uint8_t a[100], out[200]; fill(a, 100, 7);
    blank();
    assert(pat_write(&io, 3, a, 100) == 0 && pat_write(&io, 12, a, 90) == 0);
    uint8_t before[0x100000]; memcpy(before, flash, sizeof flash);
    assert(pat_heal(&io, heal_buf) == 0 && !memcmp(before, flash, sizeof flash));
    assert(pat_clear(&io, 12) == 0);
    pat_heal(&io, heal_buf);
    assert(pat_read(&io, 12, out, sizeof out) == 0 && pat_read(&io, 3, out, sizeof out) == 100);      // a cleared slot stays cleared
}
static void the_journal_lies_inside_the_pattern_area_and_never_touches_the_sounds(void) {
    uint8_t a[100]; fill(a, 100, 1);
    blank();
    memset(flash + SOUNDS_BASE, 0x5A, 0x1000);
    for (int slot = 1; slot < PAT_SLOTS; slot++) assert(pat_write(&io, slot, a, 100) == 0);
    for (int i = 0; i < 0x1000; i++) assert(flash[SOUNDS_BASE + i] == 0x5A);
    assert(PAT_JOURNAL1 + 0x1000 == PAT_END && pat_sector(24, 0) + 0x1000 == PAT_JOURNAL0);
}
// an older firmware writes slot records without the journal: what was journalled before must not come back over them
static void a_stale_journal_cannot_overwrite_what_an_older_firmware_wrote(void) {
    uint8_t a[100], b[100], out[200]; fill(a, 100, 1); fill(b, 100, 9);
    blank();
    for (int i = 0; i < 6; i++) assert(pat_write(&io, 3, a, 100) == 0);        // journal seq well past 1
    pat_head_t h = {PAT_MAGIC, 100, 0, 1, 0};                                   // the older firmware: seq 1, rsv 0, no journal
    h.crc = pat_crc(&h, b);
    assert(pat_put(&io, pat_sector(3, 0), &h, b) == 0);
    assert(pat_heal(&io, heal_buf) == 0);
    assert(pat_read(&io, 3, out, sizeof out) == 100 && !memcmp(out, b, 100));  // its work stands
    assert(pat_clear(&io, 3) == 0 && pat_heal(&io, heal_buf) == 0 && pat_read(&io, 3, out, sizeof out) == 0);   // and a clear stays a clear
}
int main(void) {
    a_stale_journal_cannot_overwrite_what_an_older_firmware_wrote();
    a_power_cut_in_a_set_write_keeps_the_old_or_the_new_after_healing();
    healing_a_clean_store_changes_nothing_and_clear_removes_the_journal_copy();
    the_journal_lies_inside_the_pattern_area_and_never_touches_the_sounds();
    the_layout_fits_between_the_kit_and_the_sounds(); write_then_read_every_slot();
    slots_do_not_touch_each_other_or_what_lies_around(); power_cut_in_the_current_pattern_keeps_the_older_copy();
    power_cut_in_a_set_or_bank_slot_reads_as_empty_never_wrong(); a_flipped_bit_reads_as_empty();
    clear_empties_one_slot(); out_of_range_slots_are_refused();
    puts("patstore: ok");
    return 0;
}
