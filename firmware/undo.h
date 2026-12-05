// SPDX-License-Identifier: GPL-3.0-or-later
// Four steps back and forward again. A step is the whole setup as it was, and, when the action wrote a sound or set
// place, what that place held. Kept in working memory: gone with the power. No hardware access.
#ifndef UNDO_H
#define UNDO_H
#include <stdint.h>
#include "store.h"

#define UNDO_STEPS 4
#define UNDO_RUN_MS 3000u                          // turns closer than this are one step

// what the step was taken before
enum { ST_KNOBS, ST_SOUND, ST_LOAD, ST_INIT, ST_CLEAR, ST_SAVE, ST_COUNT };
// knob and PRESETS turning makes room for the others: it never pushes a load, INIT, CLEAR or SAVE out
static int undo_small(int kind) { return kind == ST_KNOBS || kind == ST_SOUND; }

typedef struct {
    state_t state;                                 // the setup
    state_t set;                                   // stored 2: what set `place` held
    sound_t sound;                                 // stored 1: what own place `place` of part's list held
    uint8_t kind, stored, part, place, used;       // stored: 0 no place, 1 a sound, 2 a set; used: it held something
} step_t;

// All zero: empty. [0][..] back, [1][..] forward; the newest is the last.
typedef struct {
    step_t step[2][UNDO_STEPS];
    uint8_t count[2], turning, turn_kind;
    uint32_t last_turn;
} undo_t;

static void undo_add(undo_t *u, int way, const step_t *s, int kind) {
    int i, gone;
    if (u->count[way] == UNDO_STEPS) {             // the oldest small one goes, else the oldest
        for (gone = 0; gone < UNDO_STEPS && !undo_small(u->step[way][gone].kind); gone++)
            ;
        if (gone == UNDO_STEPS) {
            if (undo_small(kind))
                return;                            // only big ones held: this turn is not kept
            gone = 0;
        }
        for (i = gone + 1; i < UNDO_STEPS; i++)
            st_copy(&u->step[way][i - 1], &u->step[way][i], sizeof(step_t));
        u->count[way]--;
    }
    st_copy(&u->step[way][u->count[way]], s, sizeof(step_t));
    u->step[way][u->count[way]].kind = (uint8_t)kind;
    u->count[way]++;
}

static void undo_turn_end(undo_t *u) { u->turning = 0; }

// before something new changes the setup
static void undo_push(undo_t *u, const step_t *s) {
    undo_add(u, 0, s, s->kind);
    u->count[1] = 0;
    undo_turn_end(u);
}

static const step_t *undo_peek(const undo_t *u, int redo) {
    const int way = redo != 0;
    return u->count[way] ? &u->step[way][u->count[way] - 1] : 0;
}

// The step to bring back, into out; `now` (as the instrument is, with the same place's content) waits for the way back
// under the same name. 0 = nothing that way.
static int undo_take(undo_t *u, int redo, const step_t *now, step_t *out) {
    const int way = redo != 0;
    if (!u->count[way])
        return 0;
    st_copy(out, &u->step[way][u->count[way] - 1], sizeof *out);
    u->count[way]--;
    undo_add(u, 1 - way, now, out->kind);
    undo_turn_end(u);
    return 1;
}

static int undo_turn_would_start(const undo_t *u, int kind, uint32_t now_ms) {
    return !u->turning || u->turn_kind != kind || now_ms - u->last_turn >= UNDO_RUN_MS;
}

// For each knob or PRESETS turn: 1 when it begins a run (so a step is to be taken).
static int undo_turn_starts(undo_t *u, int kind, uint32_t now_ms) {
    const int starts = undo_turn_would_start(u, kind, now_ms);
    u->turning = 1;
    u->turn_kind = (uint8_t)kind;
    u->last_turn = now_ms;
    return starts;
}

#endif
