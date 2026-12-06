// SPDX-License-Identifier: GPL-3.0-or-later
// Undo on the unit (undo.h): taking a step before something changes the setup, and bringing one back. Included in
// controls.inc after its statics.
static undo_t history;
static step_t step_now, step_out;                     // too big for the stack
static state_t turn_was, turn_is;

// what set `slot` holds, or will once its waiting write is done. 1 = something
static int set_content(int slot, state_t *out)
{
    if (pending.slot == slot) {
        if (pending.clear)
            return 0;
        st_copy(out, &pending.state, sizeof *out);
        return 1;
    }
    return flash_ok && store_load(&st_io, slot, out);
}
static int set_used(int slot) { return pending.slot == slot ? !pending.clear : slot_used[slot]; }

static void bytes_zero(void *p, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++)
        ((uint8_t *)p)[i] = 0;
}

// The setup as it is, and with stored 1 or 2 what that place holds. place: own sound from 0, or set 1..8.
static void step_capture(step_t *s, int kind, int stored, int part, int place)
{
    bytes_zero(s, sizeof *s);
    state_capture(&s->state);
    s->kind = (uint8_t)kind;
    s->stored = (uint8_t)stored;
    s->part = (uint8_t)part;
    s->place = (uint8_t)place;
    if (stored == 1) {
        const soundlist_t list = sound_list(&bank, part);
        st_copy(&s->sound, &list.user[place], sizeof s->sound);
        s->used = s->sound.used;
    } else if (stored == 2) {
        s->used = (uint8_t)set_content(place, &s->set);
        if (!s->used)
            bytes_zero(&s->set, sizeof s->set);
    }
}
static void step_take(int kind, int stored, int part, int place)
{
    step_capture(&step_now, kind, stored, part, place);
    undo_push(&history, &step_now);
}

// After something that may have changed the setup captured in turn_was: a step if it did. 1 = it did.
static int step_if_changed(int kind)
{
    state_capture(&turn_is);
    if (st_same(&turn_was, &turn_is, sizeof turn_is))
        return 0;
    bytes_zero(&step_now, sizeof step_now);
    st_copy(&step_now.state, &turn_was, sizeof turn_was);
    step_now.kind = (uint8_t)kind;
    undo_push(&history, &step_now);
    return 1;
}

// Around a knob or PRESETS turn: a run of them is one step, taken only if the turn changed something.
static int turn_begin(int kind, uint32_t now)
{
    int fresh = undo_turn_would_start(&history, kind, now);
    if (fresh)
        state_capture(&turn_was);
    return fresh;
}
static void turn_done(int kind, int fresh, uint32_t now)
{
    if (fresh && !step_if_changed(kind))
        return;
    undo_turn_starts(&history, kind, now);
}

// SEL and ENV on GLO. The part on screen stays. 1 = something came back, 0 nothing that way, -1 it must wait.
static int history_move(int redo)
{
    const step_t *next = undo_peek(&history, redo);
    int stored, part, place;
    if (!next)
        return 0;
    stored = next->stored;
    part = next->part;
    place = next->place;
    if (stored == 2 && pending_blocks(&pending, place))
        return -1;                                    // another set is still to be written
    step_capture(&step_now, next->kind, stored, part, place);
    undo_take(&history, redo, &step_now, &step_out);
    state_apply(&step_out.state);
    current_slot = step_out.state.slot;
    if (stored == 1) {
        const soundlist_t list = sound_list(&bank, part);
        st_copy(&list.user[place], &step_out.sound, sizeof step_out.sound);
        bank_dirty = 1;
    } else if (stored == 2) {
        pending_restore_request(&pending, place, step_out.used ? &step_out.set : 0);
        pending_patlen = 0;                           // undo of a set's SAVE or CLEAR puts back its state, not its pattern
        pending_patclear = 0;
        if (!step_out.used && current_slot == place)
            current_slot = 0;
    }
    state_changed = 1;
    return 1;
}
