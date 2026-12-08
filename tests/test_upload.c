// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../firmware/store.h"
#include "../engine/kit.h"
#include "../firmware/upload.h"

static uint8_t flash[0x100000];
static long budget = -1;
static int fk_read(uint32_t off, void *dst, uint32_t n) { memcpy(dst, flash + off, n); return 0; }
static void inside(uint32_t off, uint32_t n) { assert(off >= UPLOAD_BASE && off + n <= UPLOAD_BASE + UPLOAD_ROOM); }
static int fk_erase(uint32_t off) {
    inside(off, 4096); assert(!(off & 4095u));
    for (uint32_t i = 0; i < 4096; i++) { if (budget == 0) return -1; if (budget > 0) budget--; flash[off + i] = 0xFF; }
    return 0;
}
static int fk_prog(uint32_t off, const void *src, uint32_t n) {
    inside(off, n);
    for (uint32_t i = 0; i < n; i++) { if (budget == 0) return -1; if (budget > 0) budget--; flash[off + i] &= ((const uint8_t *)src)[i]; }
    return 0;
}
static const flash_io_t io = {fk_read, fk_erase, fk_prog};

static uint32_t words[3000];
static uint8_t *blob = (uint8_t *)words;
static uint32_t make_kit(int seed) {                       // about 9 KB: three sectors
    kit_head_t *h = (kit_head_t *)blob;
    memset(words, 0, sizeof words);
    h->magic = KIT_MAGIC;
    h->bytes = sizeof *h + 8 * 1100;
    memcpy(h->name, "USER", 5);
    for (int i = 0; i < 8; i++) { h->lane[i].offset = sizeof *h + i * 1100; h->lane[i].samples = 2200; }
    for (uint32_t i = sizeof *h; i < h->bytes; i++) blob[i] = (uint8_t)(i * seed + (i >> 5));
    h->crc = kit_crc(h);
    return h->bytes;
}
static uint32_t pack7(const uint8_t *in, uint32_t n, uint8_t *out) {      // what the host does
    uint32_t acc = 0, nb = 0, w = 0;
    for (uint32_t i = 0; i < n; i++) {
        acc |= (uint32_t)in[i] << nb; nb += 8;
        while (nb >= 7) { out[w++] = acc & 0x7F; acc >>= 7; nb -= 7; }
    }
    if (nb) out[w++] = acc & 0x7F;
    return w;
}
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static int send(upload_t *u, int cmd, const uint8_t *body, uint32_t n) {
    uint8_t f[700] = {0x7D, 0x47, 0x42, (uint8_t)cmd};
    return upload_frame(u, f, 4 + pack7(body, n, f + 4), &io);
}
static int begin(upload_t *u, uint32_t total) { uint8_t b[4]; put32(b, total); return send(u, UP_BEGIN, b, 4); }
static int chunk(upload_t *u, uint32_t off, uint32_t len) {
    uint8_t b[600];
    put32(b, off); b[4] = (uint8_t)len; b[5] = (uint8_t)(len >> 8);
    put32(b + 6, ~kit_crc_add(0xFFFFFFFFu, blob + off, len));
    memcpy(b + 10, blob + off, len);
    return send(u, UP_CHUNK, b, 10 + len);
}
static int finish(upload_t *u, uint32_t total) {
    uint8_t b[4]; put32(b, ~kit_crc_add(0xFFFFFFFFu, blob, total)); return send(u, UP_END, b, 4);
}
static int upload_all(upload_t *u, uint32_t total) {
    int rc = begin(u, total);
    for (uint32_t at = 0; !rc && at < total; at += 512) rc = chunk(u, at, total - at < 512 ? total - at : 512);
    return rc ? rc : finish(u, total);
}
static int kit_there(void) { return kit_check(flash + UPLOAD_BASE, UPLOAD_ROOM) != NULL; }
static void blank(void) { memset(flash, 0xFF, sizeof flash); budget = -1; }

static void good_upload_becomes_the_user_kit(void) {
    upload_t u = {0};
    blank();
    assert(!kit_there());
    const uint32_t n = make_kit(3);
    assert(upload_all(&u, n) == UP_OK && kit_there() && !memcmp(flash + UPLOAD_BASE, blob, n));
    const uint32_t m = make_kit(11);                       // again, over the old one
    assert(upload_all(&u, m) == UP_OK && !memcmp(flash + UPLOAD_BASE, blob, m));
}
static void cut_anywhere_leaves_the_new_kit_or_none(void) {
    upload_t u;
    for (long cut = 0; cut < 40000; cut += 97) {
        blank();
        uint32_t n = make_kit(3);
        memset(&u, 0, sizeof u);
        assert(upload_all(&u, n) == UP_OK);
        n = make_kit(11);
        memset(&u, 0, sizeof u);
        budget = cut;
        const int rc = upload_all(&u, n);
        budget = -1;
        if (kit_there()) assert(!memcmp(flash + UPLOAD_BASE, blob, n) || rc != UP_OK);
        else assert(rc != UP_OK);
        if (rc == UP_OK) assert(kit_there() && !memcmp(flash + UPLOAD_BASE, blob, n));
    }
}
static void bad_sizes_offsets_and_crcs_are_refused(void) {
    upload_t u = {0};
    blank();
    const uint32_t n = make_kit(5);
    assert(begin(&u, UPLOAD_ROOM + 1) != UP_OK && begin(&u, 10) != UP_OK && begin(&u, 0xFFFFFFFFu) != UP_OK);
    assert(chunk(&u, 0, 512) != UP_OK);                    // no begin accepted
    assert(finish(&u, n) != UP_OK);
    assert(begin(&u, n) == UP_OK);
    assert(chunk(&u, 512, 512) != UP_OK);                  // out of order
    assert(begin(&u, n) == UP_OK && chunk(&u, 0, 512) == UP_OK);
    assert(chunk(&u, 0, 512) == UP_OK);                    // a repeat of the last one (a lost reply): accepted once more
    assert(finish(&u, n) != UP_OK);                        // not all there
    uint8_t b[600];
    put32(b, 512); b[4] = 0; b[5] = 2; put32(b + 6, 12345); memcpy(b + 10, blob + 512, 512);
    assert(send(&u, UP_CHUNK, b, 522) != UP_OK);           // wrong CRC
    assert(begin(&u, n) == UP_OK);
    for (uint32_t at = 0; at < n; at += 512) assert(chunk(&u, at, n - at < 512 ? n - at : 512) == UP_OK);
    b[0] = b[1] = b[2] = b[3] = 0;
    assert(send(&u, UP_END, b, 4) != UP_OK && !kit_there());      // wrong whole CRC: never becomes a kit
    for (uint32_t i = 0; i < UPLOAD_BASE; i++) assert(flash[i] == 0xFF);
}
static void other_sysex_is_not_ours(void) {
    upload_t u = {0};
    const uint8_t installer[] = {0x00, 0x59, 0x30, 1, 2}, other[] = {0x7D, 0x47, 0x43, 1}, tiny[] = {0x7D};
    blank();
    assert(upload_frame(&u, installer, 5, &io) == UP_NOT_MINE);
    assert(upload_frame(&u, other, 4, &io) == UP_NOT_MINE);
    assert(upload_frame(&u, tiny, 1, &io) == UP_NOT_MINE);
    assert(upload_frame(&u, NULL, 0, &io) == UP_NOT_MINE);
}
static void upload_cannot_reach_the_sound_bank(void) {
    upload_t u = {0};
    blank();
    assert(UPLOAD_BASE + UPLOAD_ROOM == 0xB0000u);                /* where the patterns begin */
    assert(begin(&u, UPLOAD_ROOM + 1) == UP_BAD);
    assert(begin(&u, 0x37000) == UP_BAD && begin(&u, 0x30000) == UP_BAD);                 /* the old room */
    assert(begin(&u, UPLOAD_ROOM) == UP_OK);
}
static int dropped;
static void note_drop(void) { dropped++; }
static void the_kit_is_dropped_only_by_a_begin_that_is_accepted(void) {
    upload_t u = {0};
    blank();
    make_kit(5);
    up_before_erase = note_drop;
    dropped = 0;
    assert(begin(&u, UPLOAD_ROOM + 1) != UP_OK && begin(&u, 10) != UP_OK);
    assert(dropped == 0);                                  // a bad begin leaves the kit that is listed alone
    assert(begin(&u, 4096) == UP_OK && dropped == 1);
    up_before_erase = 0;
}
static void a_kit_can_be_erased(void) {
    upload_t u = {0};
    blank();
    const uint32_t n = make_kit(5);
    assert(begin(&u, n) == UP_OK);
    for (uint32_t at = 0; at < n; at += 512) assert(chunk(&u, at, n - at < 512 ? n - at : 512) == UP_OK);
    assert(finish(&u, n) == UP_OK && kit_there());
    dropped = 0;
    up_before_erase = note_drop;
    assert(send(&u, UP_ERASE, 0, 0) == UP_OK);
    assert(!kit_there() && dropped == 1);                       /* gone, and the instrument was told first */
    for (uint32_t i = 0; i < UPLOAD_BASE; i++) assert(flash[i] == 0xFF);   /* nothing outside the kit's room */
    assert(send(&u, UP_ERASE, 0, 0) == UP_OK && !kit_there());  /* twice is fine */
    up_before_erase = 0;
}
int main(void) {
    upload_cannot_reach_the_sound_bank();
    good_upload_becomes_the_user_kit();
    cut_anywhere_leaves_the_new_kit_or_none();
    bad_sizes_offsets_and_crcs_are_refused();
    other_sysex_is_not_ours();
    the_kit_is_dropped_only_by_a_begin_that_is_accepted();
    a_kit_can_be_erased();
    puts("upload: ok");
    return 0;
}
