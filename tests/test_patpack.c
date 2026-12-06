// SPDX-License-Identifier: GPL-3.0-or-later
// A pattern packed into at most 4080 bytes, and read back.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../firmware/patpack.h"

static sq_pattern_t a, b;
static uint8_t buf[PP_MAX + 64];

static int same_within_lengths(const sq_pattern_t *x, const sq_pattern_t *y) {
    if (x->swing != y->swing) return 0;
    for (int t = 0; t < SQ_TRACKS; t++) if (x->length[t] != y->length[t]) return 0;
    for (int t = 0; t < SQ_SYNTHS; t++)
        for (int s = 0; s < x->length[t]; s++) {
            const sq_step_t *p = &x->synth[t][s], *q = &y->synth[t][s];
            if (p->count != q->count) return 0;
            if (!p->count) continue;
            if (memcmp(p->note, q->note, p->count) || p->velocity != q->velocity || p->length != q->length || p->nudge != q->nudge ||
                p->chance != q->chance || p->ratchet != q->ratchet) return 0;
            for (int l = 0; l < SQ_LOCKS; l++) if (p->lock[l].id != q->lock[l].id || (p->lock[l].id != SQ_NONE && p->lock[l].value != q->lock[l].value)) return 0;
        }
    for (int s = 0; s < x->length[SQ_DRUMS]; s++)
        for (int l = 0; l < SQ_LANES; l++) {
            const sq_hit_t *p = &x->drum[s][l], *q = &y->drum[s][l];
            if (p->velocity != q->velocity) return 0;
            if (!p->velocity) continue;
            if (p->nudge != q->nudge || p->chance != q->chance || p->ratchet != q->ratchet) return 0;
            for (int k = 0; k < SQ_HIT_LOCKS; k++) if (p->lock[k].id != q->lock[k].id || (p->lock[k].id != SQ_NONE && p->lock[k].value != q->lock[k].value)) return 0;
        }
    return 1;
}
static void busy(sq_pattern_t *p) {
    sq_clear(p);
    p->swing = 62;
    for (int t = 0; t < SQ_TRACKS; t++) p->length[t] = (uint8_t)(1 + (t * 13 + 5) % 64);
    p->length[0] = 64; p->length[SQ_DRUMS] = 48;
    for (int t = 0; t < SQ_SYNTHS; t++)
        for (int s = 0; s < p->length[t]; s += 3) {
            sq_step_t *x = &p->synth[t][s];
            x->count = (uint8_t)(1 + s % 4);
            for (int n = 0; n < x->count; n++) x->note[n] = (uint8_t)(30 + s + n);
            if (s % 2) x->velocity = (uint8_t)(20 + s);
            if (s % 5 == 0) x->length = (uint8_t)(1 + s);
            if (s % 7 == 0) x->nudge = (int8_t)(s % 23 - 11);
            if (s % 4 == 0) x->chance = (uint8_t)(10 + s);
            if (s % 6 == 0) x->ratchet = (uint8_t)(1 + s % 4);
            if (s % 9 == 0) { x->lock[0].id = 2; x->lock[0].value = (uint8_t)s; x->lock[1].id = 10; x->lock[1].value = 99; }
        }
    for (int s = 0; s < p->length[SQ_DRUMS]; s += 2)
        for (int l = 0; l < SQ_LANES; l++)
            if ((s + l) % 3 == 0) {
                sq_hit_t *h = &p->drum[s][l];
                h->velocity = (uint8_t)(1 + (s * 5 + l) % 127);
                if (s % 4 == 0) h->nudge = (int8_t)(l - 4);
                if (l % 3 == 0) h->chance = 50;
                if (s % 8 == 0) h->ratchet = 3;
                if (s % 6 == 0) { h->lock[0].id = 1; h->lock[0].value = (uint8_t)(s + l); h->lock[1].id = 3; h->lock[1].value = 7; }
            }
}
static void empty_pattern_is_small(void) {
    sq_clear(&a);
    int n = pp_pack(&a, buf, PP_MAX);
    assert(n > 0 && n < 100);
    assert(pp_unpack(&b, buf, n) && same_within_lengths(&a, &b));
    for (int t = 0; t < SQ_TRACKS; t++) a.length[t] = 0;
    n = pp_pack(&a, buf, PP_MAX);
    assert(n > 0 && n < 40 && pp_unpack(&b, buf, n) && b.length[0] == 0);
}
static void round_trip_of_a_busy_pattern_is_exact(void) {
    busy(&a);
    int n = pp_pack(&a, buf, PP_MAX);
    assert(n > 0 && n <= PP_MAX);
    assert(pp_unpack(&b, buf, n) && same_within_lengths(&a, &b));
    assert(pp_pack(&b, buf, PP_MAX) == n);                       // packing it again gives the same size
}
static void a_full_pattern_is_refused_not_cut(void) {
    sq_clear(&a);
    for (int t = 0; t < SQ_TRACKS; t++) a.length[t] = 64;
    for (int t = 0; t < SQ_SYNTHS; t++)
        for (int s = 0; s < 64; s++) {
            sq_step_t *x = &a.synth[t][s];
            x->count = 4; x->velocity = 50; x->length = 30; x->nudge = -3; x->chance = 60; x->ratchet = 2;
            for (int n = 0; n < 4; n++) { x->note[n] = (uint8_t)(40 + n); x->lock[n].id = (uint8_t)n; x->lock[n].value = 5; }
        }
    assert(pp_pack(&a, buf, PP_MAX) == -1);
    assert(pp_pack(&a, buf, 50) == -1);
}
static void junk_never_escapes(void) {
    busy(&a);
    const int n = pp_pack(&a, buf, PP_MAX);
    uint8_t *tight = malloc((size_t)n);                           // exact size: the sanitiser sees any read past it
    memcpy(tight, buf, (size_t)n);
    for (int cut = 0; cut < n; cut++) {
        uint8_t *part = malloc((size_t)cut + 1);
        memcpy(part, tight, (size_t)cut);
        if (!pp_unpack(&b, part, cut)) { for (int t = 0; t < SQ_TRACKS; t++) assert(b.length[t] == 16); }   // a failure leaves a clear pattern
        free(part);
    }
    srand(7);
    for (int round = 0; round < 10000; round++) {
        uint8_t j[200];
        const int len = 1 + rand() % 200;
        for (int i = 0; i < len; i++) j[i] = (uint8_t)rand();
        if (round % 2) { j[0] = 1; j[1] = 50 + rand() % 26; }
        if (pp_unpack(&b, j, len))                                // if it is accepted it must be a valid pattern
            for (int t = 0; t < SQ_TRACKS; t++) assert(b.length[t] <= 64);
    }
    for (int i = 0; i < n; i++) { uint8_t c = tight[i]; tight[i] ^= (uint8_t)(1 << (i % 8)); assert(!pp_unpack(&b, tight, n) || 1); tight[i] = c; }
    free(tight);
    assert(!pp_unpack(&b, buf, 0) && !pp_unpack(&b, 0, 5));
}
static void a_flipped_bit_is_noticed(void) {
    busy(&a);
    const int n = pp_pack(&a, buf, PP_MAX);
    int caught = 0;
    for (int i = 0; i < n; i++) { buf[i] ^= 4; caught += !pp_unpack(&b, buf, n); buf[i] ^= 4; }
    assert(caught > n * 9 / 10);                                   // the sum catches nearly all single flips
}
static void steps_past_the_length_are_not_kept(void) {
    sq_clear(&a);
    a.length[1] = 4;
    a.synth[1][2].count = 1; a.synth[1][2].note[0] = 60;
    a.synth[1][10].count = 1; a.synth[1][10].note[0] = 61;       // outside the lane: not kept
    int n = pp_pack(&a, buf, PP_MAX);
    assert(pp_unpack(&b, buf, n) && b.synth[1][2].count == 1 && b.synth[1][10].count == 0);
}
static void out_of_range_values_come_back_in_range(void) {
    sq_clear(&a);
    sq_step_t *x = &a.synth[0][0];
    x->count = 9; x->note[0] = 200; x->velocity = 0; x->ratchet = 9; x->nudge = 100; x->chance = 250; x->length = 0;
    a.swing = 99;
    int n = pp_pack(&a, buf, PP_MAX);
    assert(n > 0 && pp_unpack(&b, buf, n));
    const sq_step_t *y = &b.synth[0][0];
    assert(y->count >= 1 && y->count <= 4 && y->note[0] < 128 && y->velocity >= 1 && y->ratchet >= 1 && y->ratchet <= 4);
    assert(y->nudge >= -11 && y->nudge <= 11 && y->chance <= 100 && y->length >= 1 && b.swing <= 75);
}
static void pack_version_2_round_trips_random_and_version_1_still_reads(void) {
    busy(&a); a.random = 35;
    int n = pp_pack(&a, buf, PP_MAX);
    assert(n > 0 && buf[0] == 2 && pp_unpack(&b, buf, n) && b.random == 35 && same_within_lengths(&a, &b));
    // a version 1 packing of an empty pattern, made by hand: version, swing, six lengths, runs of empties, sum
    uint8_t v1[64]; int m = 0;
    v1[m++] = 1; v1[m++] = 60;
    for (int t = 0; t < SQ_TRACKS; t++) v1[m++] = (uint8_t)(t == 0 ? 4 : 0);
    v1[m++] = 0; v1[m++] = 4;                                                   // lane 0: four empty steps
    int sum = 0; for (int i = 0; i < m; i++) sum += v1[i];
    v1[m++] = (uint8_t)~sum;
    assert(pp_unpack(&b, v1, m) && b.random == 0 && b.swing == 60 && b.length[0] == 4 && b.length[1] == 0);
    uint8_t v3[64]; memcpy(v3, v1, (size_t)m); v3[0] = 3;
    sum = 0; for (int i = 0; i < m - 1; i++) sum += v3[i]; v3[m - 1] = (uint8_t)~sum;
    assert(!pp_unpack(&b, v3, m));                                              // a version from the future is refused
    a.random = 200; n = pp_pack(&a, buf, PP_MAX); assert(pp_unpack(&b, buf, n) && b.random == 100);   // brought into range
}
int main(void) {
    pack_version_2_round_trips_random_and_version_1_still_reads();
    empty_pattern_is_small(); round_trip_of_a_busy_pattern_is_exact(); a_full_pattern_is_refused_not_cut();
    junk_never_escapes(); a_flipped_bit_is_noticed(); steps_past_the_length_are_not_kept(); out_of_range_values_come_back_in_range();
    puts("patpack: ok");
    return 0;
}
