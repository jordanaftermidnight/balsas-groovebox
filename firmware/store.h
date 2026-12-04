// SPDX-License-Identifier: GPL-3.0-or-later
// Saving: nine objects (the autosaved state and slots 1..8), each two flash sectors. A save writes the copy that is
// not current, payload first and header last, so a power cut leaves the old one. No hardware access.
#ifndef STORE_H
#define STORE_H
#include <stdint.h>

#define STORE_BASE 0xCE000u                       // 18 sectors up to 0xE0000: nothing outside is ever touched
#define STORE_OBJECTS 9                           // 0 = autosave, 1..8 = slots
#define STORE_SECTOR 4096u
#define STORE_MAGIC 0x31534247u                   // "GBS1"
#define STORE_VERSION 3u
#define STORE_HEAD 16u
#define STORE_PAYLOAD_MAX (STORE_SECTOR - STORE_HEAD)
#define AUTOSAVE_MS 3000u

// Version 1 ends after rsv; version 2 adds the drums, version 3 their shaping. Later versions only append: older firmware reads the part it knows.
typedef struct {
    uint8_t selected, slot;
    uint8_t patch[3][11];                         // gb_patch_t's fields in order
    uint8_t rsv[5];
    uint8_t kit;
    uint8_t lane[8][3];                           // level, tune, decay
    uint8_t shape[8][5];                          // sweep, filter, drive, crunch, delay send
} state_t;

typedef struct {
    int (*read)(uint32_t off, void *dst, uint32_t n);      // 0 = ok
    int (*erase)(uint32_t off);                            // one sector
    int (*prog)(uint32_t off, const void *src, uint32_t n);
} flash_io_t;

typedef struct { uint32_t pending, since; } autosave_t;

// no C library on the device
static inline void st_copy(void *d, const void *s, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++)
        ((uint8_t *)d)[i] = ((const uint8_t *)s)[i];
}
static inline int st_same(const void *a, const void *b, uint32_t n) {
    uint32_t i;
    for (i = 0; i < n; i++)
        if (((const uint8_t *)a)[i] != ((const uint8_t *)b)[i])
            return 0;
    return 1;
}

static void state_defaults(state_t *s) {
    static const uint8_t sound[11] = {0, 64, 90, 30, 0, 2, 60, 100, 40, 40, 60};   // gb_default_patch
    int p;
    uint32_t i;
    for (i = 0; i < sizeof *s; i++)
        ((uint8_t *)s)[i] = 0;
    s->selected = 2;
    for (p = 0; p < 3; p++)
        st_copy(s->patch[p], sound, sizeof sound);
    for (p = 0; p < 8; p++) {
        s->lane[p][0] = 100;
        s->lane[p][1] = 64;
        s->lane[p][2] = 127;
        s->shape[p][0] = 64;
        s->shape[p][1] = 64;
    }
}

static void state_clamp(state_t *s) {
    int p, i;
    if (s->selected > 3)                          // 0..2 the synth parts, 3 the drums
        s->selected = 2;
    if (s->kit >= 8)
        s->kit = 0;
    for (p = 0; p < 8; p++)
        for (i = 0; i < 3; i++)
            if (s->lane[p][i] > 127)
                s->lane[p][i] = 127;
    for (p = 0; p < 8; p++)
        for (i = 0; i < 5; i++)
            if (s->shape[p][i] > 127)
                s->shape[p][i] = 127;
    if (s->slot >= STORE_OBJECTS)
        s->slot = 0;
    for (p = 0; p < 3; p++) {
        for (i = 0; i < 11; i++)
            if (s->patch[p][i] > 127)
                s->patch[p][i] = 127;
        if (s->patch[p][4] > 2)                   // the filter mode
            s->patch[p][4] = 2;
    }
}

static uint32_t store_crc(uint32_t c, const uint8_t *p, uint32_t n) {   // CRC-32, bit by bit: small and enough
    uint32_t i;
    while (n--) {
        c ^= *p++;
        for (i = 0; i < 8u; i++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return c;
}

static uint32_t store_off(int obj, int copy) { return STORE_BASE + (uint32_t)(obj * 2 + copy) * STORE_SECTOR; }

typedef struct { uint32_t magic; uint16_t version, len; uint32_t seq, crc; } store_head_t;

// 1 = a whole, undamaged record; *h filled in
static int store_check(const flash_io_t *io, int obj, int copy, store_head_t *h) {
    uint8_t chunk[64];
    uint32_t at, n, c;
    if (io->read(store_off(obj, copy), h, STORE_HEAD) || h->magic != STORE_MAGIC || h->len > STORE_PAYLOAD_MAX)
        return 0;
    c = store_crc(0xFFFFFFFFu, (const uint8_t *)&h->version, 8);        // version, len, seq
    for (at = 0; at < h->len; at += n) {
        n = h->len - at > sizeof chunk ? (uint32_t)sizeof chunk : h->len - at;
        if (io->read(store_off(obj, copy) + STORE_HEAD + at, chunk, n))
            return 0;
        c = store_crc(c, chunk, n);
    }
    return h->crc == ~c;
}

// the newer good copy, -1 if neither is good
static int store_current(const flash_io_t *io, int obj, store_head_t *h) {
    store_head_t a, b;
    int ga = store_check(io, obj, 0, &a), gb = store_check(io, obj, 1, &b);
    if (ga && (!gb || (int32_t)(a.seq - b.seq) > 0)) {
        *h = a;
        return 0;
    }
    if (!gb)
        return -1;
    *h = b;
    return 1;
}

static int store_write_record(const flash_io_t *io, int obj, int copy, uint16_t version, uint32_t seq,
                              const uint8_t *payload, uint32_t len) {
    store_head_t h = {STORE_MAGIC, version, (uint16_t)len, seq, 0}, back;
    if (obj < 0 || obj >= STORE_OBJECTS || len > STORE_PAYLOAD_MAX)
        return -1;
    h.crc = ~store_crc(store_crc(0xFFFFFFFFu, (const uint8_t *)&h.version, 8), payload, len);
    if (io->erase(store_off(obj, copy)) || io->prog(store_off(obj, copy) + STORE_HEAD, payload, len)
        || io->prog(store_off(obj, copy), &h, STORE_HEAD))
        return -2;
    return store_check(io, obj, copy, &back) && back.crc == h.crc ? 0 : -3;
}

// 1 = found a good copy; *out is then complete and in range
static int store_load(const flash_io_t *io, int obj, state_t *out) {
    store_head_t h;
    int copy;
    if (obj < 0 || obj >= STORE_OBJECTS || (copy = store_current(io, obj, &h)) < 0)
        return 0;
    state_defaults(out);
    if (io->read(store_off(obj, copy) + STORE_HEAD, out, h.len < sizeof *out ? h.len : (uint32_t)sizeof *out))
        return 0;
    state_clamp(out);
    return 1;
}

// 0 = written and read back
static int store_save(const flash_io_t *io, int obj, const state_t *in) {
    store_head_t h;
    int copy;
    uint32_t seq = 1;
    if (obj < 0 || obj >= STORE_OBJECTS)
        return -1;
    copy = store_current(io, obj, &h);
    if (copy >= 0)
        seq = h.seq + 1u;
    return store_write_record(io, obj, copy == 0 ? 1 : 0, STORE_VERSION, seq, (const uint8_t *)in, sizeof *in);
}

// A save asked for while notes sound. It keeps its own copy of the state, so a load or a knob turned while it waits
// does not change what goes into the slot.
typedef struct { int slot; state_t state; } pending_t;

static void pending_request(pending_t *p, int slot, const state_t *now_state) {
    if (slot < 1 || slot >= STORE_OBJECTS)
        return;
    p->slot = slot;
    st_copy(&p->state, now_state, sizeof p->state);
    p->state.slot = (uint8_t)slot;
}

// the slot to write (and *out) once nothing sounds, else 0
static int pending_take(pending_t *p, int voices, state_t *out) {
    int slot = p->slot;
    if (!slot || voices)
        return 0;
    p->slot = 0;
    st_copy(out, &p->state, sizeof *out);
    return slot;
}

// shown while HOME is held, in the slot view, while a save waits and while a result is flashing
static int slots_visible(int home_down, int view, int waiting_slot, int flashing_slot) {
    return home_down || view || waiting_slot || flashing_slot;
}

// Call often. changed: something to keep has just changed. 1 = write now: quiet for AUTOSAVE_MS and nothing sounding.
static int autosave_due(autosave_t *a, int changed, int voices, uint32_t now_ms) {
    if (changed) {
        a->pending = 1;
        a->since = now_ms;
    }
    if (!a->pending || voices || now_ms - a->since < AUTOSAVE_MS)
        return 0;
    a->pending = 0;
    return 1;
}

#endif
