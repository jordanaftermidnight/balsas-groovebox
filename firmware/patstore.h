// SPDX-License-Identifier: GPL-3.0-or-later
// Saved patterns (packed by patpack.h) in the flash that the user drum kit gives up: 0xB0000 up to the owner's sounds at
// 0xCC000. Slot 0 is the pattern being worked on, in two sectors written in turn; slots 1..8 are the sets', 9..24 the
// bank's, one sector each. A record has a head with its length and a CRC; a damaged one reads as empty. No hardware
// access (flash_io_t and the CRC from store.h).
#ifndef PATSTORE_H
#define PATSTORE_H
#include <stdint.h>
#include "store.h"

#define PAT_BASE 0xB0000u
#define PAT_END SOUNDS_BASE
#define PAT_MAGIC 0x31504247u                     // "GBP1"
#define PAT_HEAD 16u
#define PAT_PAYLOAD (STORE_SECTOR - PAT_HEAD)
#define PAT_CURRENT 0
#define PAT_SET1 1
#define PAT_BANK1 9
#define PAT_SLOTS 25
// The last two sectors of the area: a journal. A set or bank pattern is written there first (with its slot in the head), then
// into its own sector; at boot pat_heal finishes a write that the power cut short.
#define PAT_JOURNAL0 (PAT_END - 2u * STORE_SECTOR)
#define PAT_JOURNAL1 (PAT_END - STORE_SECTOR)

typedef struct { uint32_t magic; uint16_t len, rsv; uint32_t seq, crc; } pat_head_t;

// the sector of slot s (copy 0 or 1 for slot 0)
static uint32_t pat_sector(int slot, int copy) { return PAT_BASE + (uint32_t)(slot == 0 ? copy : slot + 1) * STORE_SECTOR; }

static uint32_t pat_crc(const pat_head_t *h, const uint8_t *payload) {
    uint32_t c = store_crc(0xFFFFFFFFu, (const uint8_t *)&h->len, 2);
    c = store_crc(c, (const uint8_t *)&h->seq, 4);
    return ~store_crc(c, payload, h->len);
}
// 1 = a whole record at off; the head is filled in
static int pat_check(const flash_io_t *io, uint32_t off, pat_head_t *h) {
    uint8_t chunk[64];
    uint32_t at, n, c;
    if (io->read(off, h, PAT_HEAD) || h->magic != PAT_MAGIC || h->len == 0 || h->len > PAT_PAYLOAD)
        return 0;
    c = store_crc(0xFFFFFFFFu, (const uint8_t *)&h->len, 2);
    c = store_crc(c, (const uint8_t *)&h->seq, 4);
    for (at = 0; at < h->len; at += n) {
        n = h->len - at > sizeof chunk ? (uint32_t)sizeof chunk : h->len - at;
        if (io->read(off + PAT_HEAD + at, chunk, n))
            return 0;
        c = store_crc(c, chunk, n);
    }
    return h->crc == ~c;
}
// the sector holding the newer good record of slot s, or 0 if none
static uint32_t pat_find(const flash_io_t *io, int slot, pat_head_t *h) {
    pat_head_t a, b;
    uint32_t sa, sb;
    int ga, gb;
    if (slot < 0 || slot >= PAT_SLOTS)
        return 0;
    sa = pat_sector(slot, 0);
    ga = pat_check(io, sa, &a);
    if (slot) {
        if (ga)
            *h = a;
        return ga ? sa : 0;
    }
    sb = pat_sector(0, 1);
    gb = pat_check(io, sb, &b);
    if (ga && (!gb || (int32_t)(a.seq - b.seq) > 0)) {
        *h = a;
        return sa;
    }
    if (!gb)
        return 0;
    *h = b;
    return sb;
}

// The packed pattern's length, 0 if the slot is empty or damaged or out holds less than it.
static int pat_read(const flash_io_t *io, int slot, uint8_t *out, int max) {
    pat_head_t h;
    uint32_t off = pat_find(io, slot, &h);
    if (!off || !out || max < (int)h.len || io->read(off + PAT_HEAD, out, h.len))
        return 0;
    return (int)h.len;
}

// the journal's record also covers which slot it is for
static uint32_t pat_jcrc(const pat_head_t *h, const uint8_t *payload) {
    uint32_t c = store_crc(0xFFFFFFFFu, (const uint8_t *)&h->len, 4);   // len and rsv
    c = store_crc(c, (const uint8_t *)&h->seq, 4);
    return ~store_crc(c, payload, h->len);
}
static int pat_jcheck(const flash_io_t *io, uint32_t off, pat_head_t *h) {
    uint8_t chunk[64];
    uint32_t at, n, c;
    if (io->read(off, h, PAT_HEAD) || h->magic != PAT_MAGIC || h->len == 0 || h->len > PAT_PAYLOAD || h->rsv < 1 || h->rsv > PAT_SLOTS - 1)
        return 0;
    c = store_crc(0xFFFFFFFFu, (const uint8_t *)&h->len, 4);
    c = store_crc(c, (const uint8_t *)&h->seq, 4);
    for (at = 0; at < h->len; at += n) {
        n = h->len - at > sizeof chunk ? (uint32_t)sizeof chunk : h->len - at;
        if (io->read(off + PAT_HEAD + at, chunk, n))
            return 0;
        c = store_crc(c, chunk, n);
    }
    return h->crc == ~c;
}
// one record into the sector at off: payload first, head last
static int pat_put(const flash_io_t *io, uint32_t off, const pat_head_t *h, const uint8_t *payload) {
    return io->erase(off) || io->prog(off + PAT_HEAD, payload, h->len) || io->prog(off, h, PAT_HEAD);
}

// Finish what a power cut left half done: a journal record newer than its slot's own is copied into the slot. buf: room
// for a payload. Returns how many slots were repaired.
static int pat_heal(const flash_io_t *io, uint8_t *buf) {
    const uint32_t jo[2] = {PAT_JOURNAL0, PAT_JOURNAL1};
    int j, healed = 0;
    for (j = 0; j < 2; j++) {
        pat_head_t h, cur;
        int slot;
        if (!pat_jcheck(io, jo[j], &h))
            continue;
        slot = (int)h.rsv;
        if (io->read(jo[j] + PAT_HEAD, buf, h.len))
            continue;
        if (pat_check(io, pat_sector(slot, 0), &cur) && (int32_t)(cur.seq - h.seq) >= 0) {
            io->erase(jo[j]);                      // the slot is as new as the journal, or newer: nothing left to finish
            continue;
        }
        {
            pat_head_t nh = {PAT_MAGIC, h.len, 0, h.seq, 0};
            nh.crc = pat_crc(&nh, buf);
            if (!pat_put(io, pat_sector(slot, 0), &nh, buf)) {
                healed++;
                io->erase(jo[j]);                  // done: a journal that stays could undo later work by an older firmware
            }
        }
    }
    return healed;
}

// 0 = written and read back. The buffer is in RAM (the flash driver programs from there).
static int pat_write(const flash_io_t *io, int slot, const uint8_t *packed, int len) {
    pat_head_t h = {PAT_MAGIC, (uint16_t)len, 0, 1, 0}, now, back;
    uint32_t off, jrn = 0;
    if (slot < 0 || slot >= PAT_SLOTS || len < 1 || len > (int)PAT_PAYLOAD || !packed)
        return -1;
    if (slot > 0) {                                // a set's or the bank's: through the journal
        const uint32_t jo[2] = {PAT_JOURNAL0, PAT_JOURNAL1};
        pat_head_t a, b, j = {PAT_MAGIC, (uint16_t)len, (uint16_t)slot, 2, 0};
        const int ga = pat_jcheck(io, jo[0], &a), gb = pat_jcheck(io, jo[1], &b);
        int into = 0;
        if (ga && (!gb || (int32_t)(a.seq - b.seq) >= 0)) {
            j.seq = a.seq + 1u;
            into = 1;                              // the older one is overwritten
        } else if (gb) {
            j.seq = b.seq + 1u;
        }
        j.crc = pat_jcrc(&j, packed);
        if (pat_put(io, jo[into], &j, packed))
            return -2;                             // nothing of the slot has been touched
        h.seq = j.seq;
        jrn = jo[into];
    }
    if (slot == 0) {
        const uint32_t cur = pat_find(io, 0, &now);
        if (cur) {
            h.seq = now.seq + 1u;
            off = cur == pat_sector(0, 0) ? pat_sector(0, 1) : pat_sector(0, 0);
        } else {
            off = pat_sector(0, 0);
        }
    } else {
        off = pat_sector(slot, 0);
    }
    h.crc = pat_crc(&h, packed);
    if (pat_put(io, off, &h, packed) || !(pat_check(io, off, &back) && back.crc == h.crc)) {
        if (jrn)
            io->erase(jrn);                        // a chip that refuses (not a power cut): the journal must not finish it later
        return -2;
    }
    if (jrn)
        io->erase(jrn);                            // the slot holds it: the journal's job is done
    return 0;
}

// 0 = the slot is empty now (both sectors of slot 0)
static int pat_clear(const flash_io_t *io, int slot) {
    const uint32_t jo[2] = {PAT_JOURNAL0, PAT_JOURNAL1};
    int j;
    if (slot < 0 || slot >= PAT_SLOTS)
        return -1;
    for (j = 0; j < 2; j++) {                      // a journal copy of this slot must not bring it back
        pat_head_t h;
        if (slot > 0 && pat_jcheck(io, jo[j], &h) && (int)h.rsv == slot && io->erase(jo[j]))
            return -2;
    }
    if (io->erase(pat_sector(slot, 0)))
        return -2;
    return slot == 0 && io->erase(pat_sector(0, 1)) ? -2 : 0;
}

#endif
