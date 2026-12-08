// SPDX-License-Identifier: GPL-3.0-or-later
// The song chain: up to 16 entries, each a bank pattern (slot 1..16, 0 = none) and a repeat count (1..8). Plays them in
// order, looping. Pure logic: no hardware, no libc. The player's side (the second buffer, the switch) is in seq.inc.
#ifndef SONG_H
#define SONG_H
#include <stdint.h>

#define SONG_MAX 16
#define SONG_BANK 16                               // the pattern bank's size
#define SONG_DEMO 4                                // the built-in demo song's patterns: slots 17 to 20 (shown D1 to D4)
#define SONG_SLOTS (SONG_BANK + SONG_DEMO)
#define SONG_REPS_MAX 8

// The same bytes as in the state record (store.h): on, len, then (slot, repeats) for each entry.
typedef struct { uint8_t on, len; uint8_t e[SONG_MAX][2]; } song_t;

static void song_defaults(song_t *s) {
    int i;
    s->on = s->len = 0;
    for (i = 0; i < SONG_MAX; i++) {
        s->e[i][0] = 0;
        s->e[i][1] = 1;
    }
}

static void song_clamp(song_t *s) {
    int i;
    s->on = s->on ? 1 : 0;
    if (s->len > SONG_MAX)
        s->len = SONG_MAX;
    for (i = 0; i < SONG_MAX; i++) {
        if (s->e[i][0] > SONG_SLOTS)
            s->e[i][0] = 0;
        if (s->e[i][1] < 1)
            s->e[i][1] = 1;
        if (s->e[i][1] > SONG_REPS_MAX)
            s->e[i][1] = SONG_REPS_MAX;
    }
}

// An entry's pattern slot turned: 0 (none), 1..16; stops at the ends. 1 = changed. i may be the entry just past the end: it is added.
static int song_turn_slot(song_t *s, int i, int dir) {
    int v;
    if (i < 0 || i >= SONG_MAX || i > s->len)
        return 0;
    v = (int)s->e[i][0] + (dir > 0 ? 1 : -1);
    if (v < 0 || v > SONG_SLOTS)
        return 0;
    if (i == s->len) {                             // the empty place after the last entry: turning it up adds one
        if (dir < 0)
            return 0;
        s->len++;
        s->e[i][1] = 1;
    }
    s->e[i][0] = (uint8_t)v;
    return 1;
}

static int song_turn_reps(song_t *s, int i, int dir) {
    int v;
    if (i < 0 || i >= s->len)
        return 0;
    v = (int)s->e[i][1] + (dir > 0 ? 1 : -1);
    if (v < 1 || v > SONG_REPS_MAX)
        return 0;
    s->e[i][1] = (uint8_t)v;
    return 1;
}

// Insert a copy of entry i before it; 1 = done (not when full or when i is outside).
static int song_insert(song_t *s, int i) {
    int k;
    if (i < 0 || i >= s->len || s->len >= SONG_MAX)
        return 0;
    for (k = s->len; k > i; k--) {
        s->e[k][0] = s->e[k - 1][0];
        s->e[k][1] = s->e[k - 1][1];
    }
    s->len++;
    return 1;
}

static int song_delete(song_t *s, int i) {
    int k;
    if (i < 0 || i >= s->len)
        return 0;
    for (k = i; k < s->len - 1; k++) {
        s->e[k][0] = s->e[k + 1][0];
        s->e[k][1] = s->e[k + 1][1];
    }
    s->len--;
    s->e[s->len][0] = 0;
    s->e[s->len][1] = 1;
    return 1;
}

static int song_playable(const song_t *s, int i, uint16_t used) {
    if (i < 0 || i >= s->len || s->e[i][0] < 1 || s->e[i][0] > SONG_SLOTS)
        return 0;
    return s->e[i][0] > SONG_BANK || ((used >> (s->e[i][0] - 1)) & 1u);       // the demo's are always there
}

// The next entry after `from` (-1: the first) that has a pattern in the bank, going round; -1 if none does.
static int song_next(const song_t *s, int from, uint16_t used) {
    int k;
    for (k = 1; k <= s->len; k++) {
        const int i = (from + k + s->len) % s->len;
        if (s->len && song_playable(s, i, used))
            return i;
    }
    return -1;
}

// The player's place in the chain.
typedef struct { int8_t idx; uint8_t left; uint16_t ticks; } songplay_t;      // left: bars of this entry still to play, this one included

// Start at the first playable entry. Returns its bank slot (1..16), or 0 when there is nothing to play.
static int songplay_begin(songplay_t *p, const song_t *s, uint16_t used) {
    const int i = s->on ? song_next(s, -1, used) : -1;
    p->ticks = 0;
    p->idx = (int8_t)i;
    p->left = 0;
    if (i < 0)
        return 0;
    p->left = s->e[i][1];
    return s->e[i][0];
}

// Where the chain goes when this bar ends: the entry (the same one while bars are left) and whether it is another pattern.
static int songplay_peek(const songplay_t *p, const song_t *s, uint16_t used, int *another) {
    if (p->idx >= 0 && p->left > 1) {              // more bars of this entry
        *another = 0;
        return p->idx;
    }
    *another = 1;
    return song_next(s, p->idx, used);
}

// The bar has ended. Moves on; returns 1 when the pattern must change (to the slot in *slot), 0 to go on with this one.
static int songplay_bar(songplay_t *p, const song_t *s, uint16_t used, int *slot) {
    int another, i;
    p->ticks = 0;
    if (p->idx < 0)
        return 0;
    i = songplay_peek(p, s, used, &another);
    if (!another) {
        p->left--;
        return 0;
    }
    if (i < 0)
        return 0;                                  // nothing else to play: this pattern goes on
    p->idx = (int8_t)i;
    p->left = s->e[i][1];
    *slot = s->e[i][0];
    return 1;
}
#endif
