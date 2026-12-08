// SPDX-License-Identifier: GPL-3.0-or-later
// Loading a set and the SAVE menu's actions on a set, a bank place and a sound.
// Part of controls.inc (included from it, in main.c's single translation unit).

static void slot_flash(int slot, uint16_t color, uint32_t now)
{
    flash_slot = slot;
    flash_color = color;
    flash_until = now + FLASH_MS;
}

static void slot_load(int slot, uint32_t now)
{
    state_t s, current;
    uint32_t p;
    if (!flash_ok || !set_content(slot, &s)) {       // what the set holds, also while its write still waits
        slot_flash(slot, RED, now);                  // nothing there
        return;
    }
    state_capture(&turn_was);
    for (p = 0; p < GB_PARTS; p++)                   // a changed sound waits at 00, whatever the slot brings
        part_stash((int)p);
    state_capture(&current);
    state_from_slot(&s, &current);
    select_part(s.selected);                         // releases keys held on the old part
    state_apply(&s);
    arps_apply(&s);
    song_apply(&s);
    pattern_load_set(slot);
    current_slot = (uint8_t)slot;
    state_changed = 1;
    step_if_changed(ST_LOAD);
    slot_flash(slot, GRN, now);
}

// where SAVE offers to put a set: the one in use, else the first empty one
static int set_place(void)
{
    int i;
    if (current_slot)
        return current_slot - 1;
    for (i = 1; i < STORE_OBJECTS; i++)
        if (!slot_used[i])
            return i - 1;
    return 0;
}
static void save_place_default(void)
{
    if (panel.what == WHAT_PATTERN) {                // the first empty bank place, else the first
        int i;
        panel.place = 0;
        for (i = 15; i >= 0; i--)
            if (!((bankpat_used >> i) & 1u))
                panel.place = (int8_t)i;
    } else if (panel.what == WHAT_SET) {
        panel.place = (int8_t)set_place();
    } else if (selected != MIDI_DRUMS) {             // the drums have no sound places
        const soundlist_t list = sound_list(&bank, selected);
        panel.place = (int8_t)save_place(&browse[selected], &list);
    }
}

// The menu's action on a set. 1 = done; 0 = nothing to do, or another set is still to be written.
static int set_action(int action, int slot, uint32_t now)
{
    state_t s, current;
    uint32_t p;
    if (action == AC_INIT) {
        state_capture(&turn_was);
        for (p = 0; p < GB_PARTS; p++)               // a changed sound waits at 00
            part_stash((int)p);
        state_capture(&current);
        state_init(&s, &current, &bank);
        state_apply(&s);
        arps_apply(&s);
        song_apply(&s);
        pattern_load_packed(0, 0);
        current_slot = 0;
        step_if_changed(ST_INIT);
    } else if (pending_blocks(&pending, slot) || (action != AC_SAVE && !set_used(slot))) {
        return 0;
    } else if (action == AC_LOAD) {
        if (pending.slot == slot)
            return 0;                                // not written yet
        slot_load(slot, now);
        return 1;
    } else if (action == AC_CLEAR) {
        step_take(ST_CLEAR, 2, 0, slot);
        pending_clear_request(&pending, slot);
        pending_patlen = 0;
        pending_patclear = 0;
        if (current_slot == slot)
            current_slot = 0;
    } else {
        step_take(ST_SAVE, 2, 0, slot);
        const int n = pp_pack(&pattern, pat_buf, PP_MAX);   // packed apart: a waiting snapshot is never half overwritten
        state_capture(&s);                           // as it is now; written when nothing sounds
        pending_request(&pending, slot, &s);
        pending_patlen = 0;
        pending_patclear = 0;
        if (n > 0) {
            int i;
            for (i = 0; i < n; i++)
                pending_pat[i] = pat_buf[i];
            pending_patlen = n;
        } else {
            pending_patclear = 1;                    // no pattern to keep: the set's old one must not stay under new sounds
            pat_full_until = ms + 1500u;             // the sounds are saved, the pattern too full to go with them
        }
        return 1;
    }
    state_changed = 1;
    return 1;
}

// The menu's action on a bank place (0..15). 1 = done, 0 = nothing to do, or another bank write is still waiting.
// SAVE keeps the pattern as it is now and writes it when nothing sounds.
static int bank_action(int action, int place)
{
    const int used = (bankpat_used >> place) & 1;
    if (action == AC_INIT) {
        pattern_load_packed(0, 0);
        return 1;
    }
    if (bankpat_slot && bankpat_slot != place + 1)
        return 0;                                    // another place is still being written
    if (action == AC_SAVE) {
        int i;
        const int n = pp_pack(&pattern, pat_buf, PP_MAX);
        if (n < 0) {
            pat_full_until = ms + 1500u;             // too full to keep: nothing changes
            return 0;
        }
        for (i = 0; i < n; i++)
            bankpat_buf[i] = pat_buf[i];
        bankpat_len = n;
        bankpat_slot = (uint8_t)(place + 1);
        bankpat_clear = 0;
        bankpat_used |= (uint16_t)(1u << place);
        return 1;
    }
    if (!used)
        return 0;
    if (action == AC_LOAD) {
        if (bankpat_slot == place + 1 && !bankpat_clear) {
            pattern_load_packed(bankpat_buf, bankpat_len);        // not written yet: what it will hold
            return 1;
        }
        {
            const int n = flash_ok ? pat_read(&st_io, PAT_BANK1 + place, pat_buf, (int)sizeof pat_buf) : 0;
            return n > 0 && pattern_load_packed(pat_buf, n);
        }
    }
    bankpat_slot = (uint8_t)(place + 1);             // CLEAR
    bankpat_clear = 1;
    bankpat_used &= (uint16_t)~(1u << place);
    return 1;
}

// the same for the selected part's sound, or the drums' settings
static int sound_action(int action, int place)
{
    state_t s;
    uint32_t i;
    if (selected == MIDI_DRUMS) {                    // INIT only: the lanes and the drum effect sends
        state_capture(&turn_was);
        state_capture(&s);
        state_init_drums(&s);
        drums_apply(&s);
        for (i = FX_DRUM_REVERB; i <= FX_DRUM_CHORUS; i++)
            fx_now[i] = s.fx[i];
        fx_apply();
        if (!step_if_changed(ST_INIT))
            return 0;
        state_changed = 1;
        return 1;
    }
    {
        const soundlist_t list = sound_list(&bank, selected);
        if (action == AC_INIT) {
            state_capture(&turn_was);
            part_goto_sound(selected, &bank, 1);
            if (!step_if_changed(ST_INIT))
                return 0;                            // it is there already
        } else if (action == AC_SAVE) {
            step_take(ST_SAVE, 1, selected, place);
            part_save_sound(selected, &bank, place);
            bank_dirty = 1;
        } else if (!list.user[place].used) {
            return 0;
        } else if (action == AC_LOAD) {
            state_capture(&turn_was);
            part_goto_sound(selected, &bank, list.nfactory + 1 + place);
            if (!step_if_changed(ST_LOAD))
                return 0;                            // already playing it
        } else {
            step_take(ST_CLEAR, 1, selected, place);
            sounds_clear(&list, place);
            parts_cleared(&bank, selected, place);
            bank_dirty = 1;
        }
    }
    state_changed = 1;
    return 1;
}
