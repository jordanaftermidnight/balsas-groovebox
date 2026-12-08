// SPDX-License-Identifier: GPL-3.0-or-later
// The step view's editing and recording: pattern load, undo and write-back, held-step edits, REC keys and knobs.
// Part of controls.inc (included from it, in main.c's single translation unit).

// the track the step view edits: the selected part, or the drums
static int seq_track(void) { return selected == MIDI_DRUMS ? SQ_DRUMS : selected; }

static void seq_key(int down, int key, int note)      // main loop
{
    uint32_t f = irq_save();
    if (down)
        se_key_down(&stepedit, &pattern, seq_track(), key, note);
    else
        se_key_up(&stepedit, &pattern, seq_track(), key);
    seq_release_locked(seq_track());                  // a step may have gone: no lock stays on for it
    pattern_touched();
    irq_restore(f);
}

static int seq_length(void) { return pattern.length[seq_track()]; }

// The pattern is replaced (a set loaded, the bank, init, undo): the notes and locks of the old one go with it.
// Call inside an irq_save stretch.
static void pattern_replaced_locked(void)
{
    seq_unlock = 0x1FFFu;
    stepedit.held = stepedit.acted = 0;
    se_page(&stepedit, 0, pattern.length[seq_track()]);
    seqrec.cursor = 0;
}

// len > 0: unpack that; 0: an empty pattern. The old one is kept for undo. 1 = done, 0 = the bytes were no pattern
// (then the old one stays).
static int pattern_load_packed(const uint8_t *p, int len)
{
    uint32_t f;
    int ok = 1;
    if (len > 0 && !pp_valid(p, len))
        return 0;                                 // not a pattern this firmware reads: nothing is touched, not even undo
    pu_keep(&pat_undo, &pattern);
    f = irq_save();
    if (len > 0)
        ok = pp_unpack(&pattern, p, len);
    else
        sq_clear(&pattern);
    if (!ok && pat_undo.len > 0)
        pp_unpack(&pattern, pat_undo.data, pat_undo.len);
    pattern_replaced_locked();
    irq_restore(f);
    pattern_touched();
    return ok;
}

// the previous pattern back, or (pressed again) the one it replaced. 1 = something changed
static int pattern_undo(void)
{
    const int n = pat_undo.len > 0 ? pp_pack(&pattern, pat_buf, PP_MAX) : 0;   // before the interrupts stop
    uint32_t f = irq_save();
    const int ok = pu_swap_packed(&pat_undo, &pattern, pat_buf, n);
    if (ok)
        pattern_replaced_locked();
    irq_restore(f);
    if (ok)
        pattern_touched();
    return ok;
}

// the pattern as it is now becomes the undo step (EDIT + SEQ brings it back)
static void pattern_keep_for_undo(void) { pu_keep(&pat_undo, &pattern); }

// a set's pattern, from where its write still waits or from the flash; none stored: the pattern stays as it is
static void pattern_load_set(int slot)
{
    if (pending.slot == slot && !pending.clear && pending_patlen > 0) {
        pattern_load_packed(pending_pat, pending_patlen);
        return;
    }
    if (flash_ok) {
        const int n = pat_read(&st_io, PAT_SET1 + slot - 1, pat_buf, (int)sizeof pat_buf);
        if (n > 0)
            pattern_load_packed(pat_buf, n);
    }
}

// the step held in the step view (its number in the lane), -1 if none or beyond the lane
static int seq_held_step(void)
{
    int i;
    for (i = 0; i < 16; i++)
        if ((stepedit.held >> i) & 1u) {
            const int step = stepedit.page * 16 + i;
            return step < pattern.length[seq_track()] ? step : -1;
        }
    return -1;
}

// a change to the held step: R_STEP detail, R_LOCK a lock. An empty step takes nothing. The release no longer toggles.
static int seq_edit_step(int kind, int id, int steps)
{
    const int step = seq_held_step(), track = seq_track();
    int done = 0;
    uint32_t f;
    if (step < 0)
        return 0;
    f = irq_save();
    if (track == SQ_DRUMS) {
        sq_hit_t *h = &pattern.drum[step][stepedit.lane & 7];
        if (h->velocity) {
            if (kind == R_STEP) {
                sd_hit_adjust(h, id, steps);
                done = 1;
            } else {
                done = sd_lock_set(h->lock, SQ_HIT_LOCKS, id, *drum_value(stepedit.lane & 7, id), steps, 0, 127, 4);
            }
        }
    } else {
        sq_step_t *x = &pattern.synth[track][step];
        if (x->count) {
            if (kind == R_STEP) {
                sd_step_adjust(x, id, steps);
                done = 1;
            } else {
                const param_t *pm = &PARAMS[id];
                uint8_t v[SP_COUNT];
                patch_values_locked(track, v);
                done = sd_lock_set(x->lock, SQ_LOCKS, id, v[id], steps, pm->min, pm->max, pm->step);
            }
        }
    }
    if (done) {
        stepedit.acted |= stepedit.held;
        pattern_touched();
    }
    irq_restore(f);
    return done;
}

// REC: a key played, or a knob turned, goes into the pattern. Pos and write in one stretch, so the tick cannot move between.
static struct { uint8_t live; int8_t track; uint8_t step; uint32_t t0; } rec_hold[27];   // the recorded note of each key down

static void rec_key(int key, int drum, int lane, int note)
{
    uint32_t f;
    if (!seqrec.armed || panel.page == PG_SEQ || ci.on)
        return;                                       // (not while counting in)
    f = irq_save();
    if (seq_running) {
        if (drum)
            sr_hit(&seqrec, &pattern, lane, player.pos[SQ_DRUMS] - 1, 100);
        else {
            const int step = sr_note(&seqrec, &pattern, selected, player.pos[selected] - 1, note, 100);
            if (step >= 0 && key >= 0 && key < 27) {
                rec_hold[key].live = 1;
                rec_hold[key].track = (int8_t)selected;
                rec_hold[key].step = (uint8_t)step;
                rec_hold[key].t0 = player.tick;
            }
        }
    } else if (drum) {
        sr_hit_step(&seqrec, &pattern, lane, 100);
    } else {
        sr_step_note(&seqrec, &pattern, selected, note);
    }
    pattern_touched();
    irq_restore(f);
}
// A key is let go: the note it recorded lasts as long as it was held
static void rec_release(int key)
{
    uint32_t f;
    if (key < 0 || key >= 27 || !rec_hold[key].live)
        return;
    rec_hold[key].live = 0;
    f = irq_save();
    if (seq_running && sr_length(&pattern, rec_hold[key].track, rec_hold[key].step, (int)(player.tick - rec_hold[key].t0)))
        pattern_touched();
    irq_restore(f);
}
static void rec_knob(int track, int id, int value)   // motion record: a lock on the step under the playhead
{
    uint32_t f;
    if (!seqrec.armed || !seq_running || panel.page == PG_SEQ)
        return;
    f = irq_save();
    if (sr_lock(&pattern, track, player.pos[track >= SQ_DRUMS ? SQ_DRUMS : track] - 1, id, value))
        pattern_touched();
    irq_restore(f);
}

// hold a step and press SEQ: its detail and locks go back to the defaults
static void seq_reset_step(void)
{
    const int step = seq_held_step(), track = seq_track();
    uint32_t f;
    if (step < 0)
        return;
    f = irq_save();
    if (track == SQ_DRUMS)
        sd_hit_reset(&pattern.drum[step][stepedit.lane & 7]);
    else
        sd_step_reset(&pattern.synth[track][step]);
    stepedit.acted |= stepedit.held;
    seq_release_locked(track);
    pattern_touched();
    irq_restore(f);
}
