// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdint.h>
#include "adpcm.h"
#include "kit.h"

// Worked by hand from the published IMA step and index tables.
static void adpcm_matches_reference_vectors() {
    static const unsigned in[8] = {7, 7, 7, 7, 15, 0, 8, 4};
    static const int out[8] = {11, 41, 104, 240, -53, -11, -49, 264};
    adpcm_t s = {0, 0};
    for (int i = 0; i < 8; i++) assert(adpcm_step(&s, in[i]) == out[i]);
    adpcm_t t = {0, 0};
    for (int i = 0; i < 2000; i++) adpcm_step(&t, 7);            // saturates, never overflows
    assert(t.pred == 32767 && t.idx == 88);
    for (int i = 0; i < 2000; i++) adpcm_step(&t, 15);
    assert(t.pred == -32768);
    for (int i = 0; i < 2000; i++) adpcm_step(&t, 0);
    assert(t.idx == 0);
}

static uint8_t blob[4096];
static kit_head_t *good_kit() {
    std::memset(blob, 0, sizeof blob);
    kit_head_t *h = reinterpret_cast<kit_head_t *>(blob);
    h->magic = KIT_MAGIC;
    h->bytes = sizeof(kit_head_t) + 8 * 16;
    std::memcpy(h->name, "TEST", 5);
    for (int i = 0; i < KIT_LANES; i++) { h->lane[i].offset = sizeof(kit_head_t) + i * 16; h->lane[i].samples = 32; }
    for (uint32_t i = sizeof(kit_head_t); i < h->bytes; i++) blob[i] = (uint8_t)(i * 7);
    h->crc = kit_crc(h);
    return h;
}
static void kit_check_accepts_a_good_kit() {
    good_kit();
    assert(kit_check(blob, sizeof blob) != nullptr);
    assert(kit_check(blob, reinterpret_cast<kit_head_t *>(blob)->bytes) != nullptr);
}
static void kit_check_rejects() {
    kit_head_t *h = good_kit(); h->magic ^= 1; assert(!kit_check(blob, sizeof blob));
    h = good_kit(); blob[sizeof(kit_head_t) + 3] ^= 1; assert(!kit_check(blob, sizeof blob));
    h = good_kit(); h->lane[2].offset = h->bytes - 4; h->crc = kit_crc(h); assert(!kit_check(blob, sizeof blob));
    h = good_kit(); h->lane[2].offset = 4; h->crc = kit_crc(h); assert(!kit_check(blob, sizeof blob));
    h = good_kit(); h->lane[2].samples = 0xFFFFFFFFu; h->crc = kit_crc(h); assert(!kit_check(blob, sizeof blob));
    h = good_kit(); assert(!kit_check(blob, h->bytes - 1));
    h = good_kit(); h->bytes = 0xFFFFFFF0u; assert(!kit_check(blob, sizeof blob));
    h = good_kit(); h->bytes = 8; assert(!kit_check(blob, sizeof blob));
    std::memset(blob, 0xFF, sizeof blob); assert(!kit_check(blob, sizeof blob));
    std::srand(1);
    for (int n = 0; n < 200; n++) {
        for (size_t i = 0; i < sizeof blob; i++) blob[i] = (uint8_t)std::rand();
        if (n & 1) reinterpret_cast<kit_head_t *>(blob)->magic = KIT_MAGIC;
        assert(!kit_check(blob, sizeof blob));
    }
    assert(!kit_check(blob, 4) && !kit_check(nullptr, 100));
}

int main() {
    adpcm_matches_reference_vectors();
    kit_check_accepts_a_good_kit();
    kit_check_rejects();
    std::puts("drums: ok");
    return 0;
}
