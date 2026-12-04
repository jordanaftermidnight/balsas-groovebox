// SPDX-License-Identifier: GPL-3.0-or-later
// A drum kit as it lies in flash: a header, then each lane's ADPCM. Nothing is used before kit_check accepts it.
#ifndef GB_KIT_H
#define GB_KIT_H
#include <stddef.h>
#include <stdint.h>

#define KIT_MAGIC 0x314B4247u                    // "GBK1"
#define KITS_MAGIC 0x534B4247u                   // "GBKS": a count, then that many kits, each at a multiple of 4
#define KIT_LANES 8

typedef struct { uint32_t offset, samples; uint8_t choke, rsv[3]; } kit_lane_t;   // offset from the kit's start
typedef struct { uint32_t magic, bytes; char name[12]; kit_lane_t lane[KIT_LANES]; uint32_t crc; } kit_head_t;

static inline uint32_t kit_crc_add(uint32_t c, const uint8_t *p, uint32_t n) {
    static const uint32_t t[16] = {0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u,
                                   0x4DB26158u, 0x5005713Cu, 0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
                                   0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};   // CRC-32, a nibble at a time
    while (n--) {
        c ^= *p++;
        c = (c >> 4) ^ t[c & 15u];
        c = (c >> 4) ^ t[c & 15u];
    }
    return c;
}

// over the whole kit but the crc field itself
static inline uint32_t kit_crc(const kit_head_t *h) {
    const uint8_t *p = (const uint8_t *)h;
    uint32_t c = kit_crc_add(0xFFFFFFFFu, p, (uint32_t)offsetof(kit_head_t, crc));
    return ~kit_crc_add(c, p + sizeof *h, h->bytes - (uint32_t)sizeof *h);
}

// room: how many bytes may be read at blob (4-byte aligned). NULL if anything is wrong.
static inline const kit_head_t *kit_check(const void *blob, uint32_t room) {
    const kit_head_t *h = (const kit_head_t *)blob;
    int i;
    if (!blob || room < sizeof *h || h->magic != KIT_MAGIC || h->bytes < sizeof *h || h->bytes > room)
        return 0;
    for (i = 0; i < KIT_LANES; i++) {
        const kit_lane_t *l = &h->lane[i];
        if (l->offset < sizeof *h || l->offset > h->bytes || l->samples / 2u + (l->samples & 1u) > h->bytes - l->offset)
            return 0;
    }
    return kit_crc(h) == h->crc ? h : 0;
}

static inline uint32_t kits_count(const void *blob, uint32_t room) {
    const uint32_t *w = (const uint32_t *)blob;
    return blob && room >= 8u && w[0] == KITS_MAGIC && w[1] <= 16u ? w[1] : 0u;
}

// kit number k of a "GBKS" list, NULL if it or one before it is wrong
static inline const kit_head_t *kits_get(const void *blob, uint32_t room, int k) {
    const uint8_t *p = (const uint8_t *)blob;
    uint32_t at = 8;
    int i;
    if (k < 0 || (uint32_t)k >= kits_count(blob, room))
        return 0;
    for (i = 0;; i++) {
        const kit_head_t *h = kit_check(p + at, room - at);
        if (!h)
            return 0;
        if (i == k)
            return h;
        at += (h->bytes + 3u) & ~3u;
        if (at >= room)
            return 0;
    }
}

#endif
