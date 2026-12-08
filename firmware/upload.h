// SPDX-License-Identifier: GPL-3.0-or-later
// Receiving a user kit over SysEx: F0 7D 47 42 <command> <body, 7-bit packed> F7. The kit's header is written last,
// so the area holds the whole new kit or none. No hardware access (flash_io_t from store.h, the format from kit.h).
#ifndef UPLOAD_H
#define UPLOAD_H
#include <stddef.h>
#include <stdint.h>

#define UPLOAD_BASE 0x97000u
#define UPLOAD_ROOM 0x19000u                      // up to 0xB0000, where the saved patterns begin (patstore.h); 100 KB
#define UPLOAD_CHUNK 512u

enum { UP_BEGIN = 1, UP_CHUNK = 2, UP_END = 3, UP_ERASE = 4 };
enum { UP_NOT_MINE = -1, UP_OK = 0, UP_BAD = 1, UP_BUSY = 2, UP_FLASH = 3 };

typedef struct {
    uint32_t total, got, last;                    // bytes announced, received, and where the last chunk began
    uint8_t active;
    uint32_t head[sizeof(kit_head_t) / 4u];       // kept back until everything else is in and checked
} upload_t;

static uint32_t up_unpack7(const uint8_t *in, uint32_t n, uint8_t *out, uint32_t room) {
    uint32_t acc = 0, bits = 0, w = 0, i;
    for (i = 0; i < n; i++) {
        acc |= (uint32_t)(in[i] & 127u) << bits;
        bits += 7;
        if (bits >= 8) {
            if (w >= room)
                return 0;
            out[w++] = (uint8_t)acc;
            acc >>= 8;
            bits -= 8;
        }
    }
    return w;
}
static uint32_t up_get32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void (*up_before_erase)(void);            // called once a begin is accepted, before the flash changes (the listed kit goes)

static int up_begin(upload_t *u, const uint8_t *b, uint32_t n, const flash_io_t *io) {
    uint32_t total, i;
    u->active = 0;
    if (n < 4u)
        return UP_BAD;
    total = up_get32(b);
    if (total < sizeof(kit_head_t) || total > UPLOAD_ROOM)
        return UP_BAD;
    if (up_before_erase)
        up_before_erase();
    if (io->erase(UPLOAD_BASE))                   // the old kit is gone from here on
        return UP_FLASH;
    for (i = 0; i < sizeof u->head / 4u; i++)
        u->head[i] = 0;
    u->total = total;
    u->got = 0;
    u->last = 0xFFFFFFFFu;
    u->active = 1;
    return UP_OK;
}

static int up_chunk(upload_t *u, const uint8_t *b, uint32_t n, const flash_io_t *io) {
    uint32_t off, len, i, s;
    const uint8_t *d;
    if (!u->active || n < 10u)
        return UP_BAD;
    off = up_get32(b);
    len = (uint32_t)b[4] | (uint32_t)b[5] << 8;
    d = b + 10;
    if (!len || len > UPLOAD_CHUNK || n - 10u < len || ~kit_crc_add(0xFFFFFFFFu, d, len) != up_get32(b + 6))
        return UP_BAD;
    if (off == u->last && off + len == u->got)     // sent again because the reply was lost
        return UP_OK;
    if (off != u->got || len > u->total - off)
        return UP_BAD;
    for (i = 0; i < len && off + i < sizeof(kit_head_t); i++)
        ((uint8_t *)u->head)[off + i] = d[i];
    for (s = (off + 4095u) & ~4095u; s < off + len; s += 4096u)    // sectors this chunk is the first to reach
        if (s && io->erase(UPLOAD_BASE + s))
            goto fail;
    if (off + len > sizeof(kit_head_t)) {
        uint32_t from = off < sizeof(kit_head_t) ? (uint32_t)sizeof(kit_head_t) - off : 0u;
        if (io->prog(UPLOAD_BASE + off + from, d + from, len - from))
            goto fail;
    }
    u->last = off;
    u->got = off + len;
    return UP_OK;
fail:
    u->active = 0;
    return UP_FLASH;
}

// the CRCs of the kit as received: the header from RAM, the rest read back from the flash
static int up_sums(upload_t *u, const flash_io_t *io, uint32_t *whole, uint32_t *own) {
    uint8_t chunk[64];
    uint32_t at, n;
    uint32_t a = kit_crc_add(0xFFFFFFFFu, (const uint8_t *)u->head, (uint32_t)sizeof(kit_head_t));
    uint32_t k = kit_crc_add(0xFFFFFFFFu, (const uint8_t *)u->head, (uint32_t)offsetof(kit_head_t, crc));
    for (at = (uint32_t)sizeof(kit_head_t); at < u->total; at += n) {
        n = u->total - at > sizeof chunk ? (uint32_t)sizeof chunk : u->total - at;
        if (io->read(UPLOAD_BASE + at, chunk, n))
            return -1;
        a = kit_crc_add(a, chunk, n);
        k = kit_crc_add(k, chunk, n);
    }
    *whole = ~a;
    *own = ~k;
    return 0;
}

static int up_end(upload_t *u, const uint8_t *b, uint32_t n, const flash_io_t *io) {
    const kit_head_t *h = (const kit_head_t *)u->head;
    uint32_t whole, own, i;
    if (!u->active || n < 4u || u->got != u->total)
        return UP_BAD;
    u->active = 0;
    if (up_sums(u, io, &whole, &own))
        return UP_FLASH;
    if (whole != up_get32(b) || h->magic != KIT_MAGIC || h->bytes != u->total || h->crc != own)
        return UP_BAD;
    for (i = 0; i < KIT_LANES; i++) {
        const kit_lane_t *l = &h->lane[i];
        if (l->offset < sizeof *h || l->offset > h->bytes || l->samples / 2u + (l->samples & 1u) > h->bytes - l->offset)
            return UP_BAD;
    }
    if (io->prog(UPLOAD_BASE, u->head, (uint32_t)sizeof(kit_head_t)) || up_sums(u, io, &whole, &own))
        return UP_FLASH;
    if (io->read(UPLOAD_BASE, u->head, (uint32_t)sizeof(kit_head_t)) || h->magic != KIT_MAGIC || h->crc != own)
        return UP_FLASH;
    return UP_OK;
}

// p: a received SysEx without F0 and F7. UP_NOT_MINE leaves it for whoever else reads SysEx (the updater).
static int upload_frame(upload_t *u, const uint8_t *p, uint32_t n, const flash_io_t *io) {
    static uint8_t body[10 + UPLOAD_CHUNK + 8];   // in RAM: the flash driver programs from it
    uint32_t len;
    if (!p || n < 4u || p[0] != 0x7Du || p[1] != 0x47u || p[2] != 0x42u)
        return UP_NOT_MINE;
    len = up_unpack7(p + 4, n - 4u, body, (uint32_t)sizeof body);
    switch (p[3]) {
    case UP_BEGIN: return up_begin(u, body, len, io);
    case UP_CHUNK: return up_chunk(u, body, len, io);
    case UP_END: return up_end(u, body, len, io);
    case UP_ERASE:                                // take the user kit away: its first sector goes, and with it the header
        u->active = 0;
        if (up_before_erase)
            up_before_erase();
        return io->erase(UPLOAD_BASE) ? UP_FLASH : UP_OK;
    }
    return UP_BAD;
}

#endif
