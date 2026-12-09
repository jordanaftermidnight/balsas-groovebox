// SPDX-License-Identifier: GPL-3.0-or-later
// The song chain, the main loop's part (seq.inc has the audio interrupt's): bring the first pattern when a chain starts, and
// the next one while the current one plays, from the pattern bank (only reads: nothing is written while a chain plays).
// Returns 1 when the screen should be drawn again.
// One of the demo song's patterns (0..3), built from the tables in demosong.h
static void demo_pattern(int n, sq_pattern_t *p)
{
    uint32_t i;
    int t;
    sq_clear(p);
    for (t = 0; t < SQ_TRACKS; t++)
        p->length[t] = DEMO_LEN[n];
    p->swing = DEMO_SWING[n];
    for (i = 0; i < sizeof DEMO_HITS / sizeof DEMO_HITS[0]; i++)
        if (DEMO_HITS[i].pat == n) {
            sq_hit_t *h = &p->drum[DEMO_HITS[i].step][DEMO_HITS[i].lane];
            h->velocity = DEMO_HITS[i].vel;
            if (DEMO_HITS[i].ratchet > 1)
                h->ratchet = DEMO_HITS[i].ratchet;
        }
    for (i = 0; i < sizeof DEMO_LOCKS / sizeof DEMO_LOCKS[0]; i++)
        if (DEMO_LOCKS[i].pat == n) {
            sq_step_t *x = &p->synth[DEMO_LOCKS[i].track][DEMO_LOCKS[i].step];
            int k = 0;
            while (k < SQ_LOCKS - 1 && x->lock[k].id != SQ_NONE)
                k++;
            x->lock[k].id = DEMO_LOCKS[i].kind == DEMO_LK_CUTOFF ? SP_CUTOFF : SP_TIMBRE;
            x->lock[k].value = DEMO_LOCKS[i].value;
        }
    for (i = 0; i < sizeof DEMO_NOTES / sizeof DEMO_NOTES[0]; i++)
        if (DEMO_NOTES[i].pat == n) {
            sq_step_t *x = &p->synth[DEMO_NOTES[i].track][DEMO_NOTES[i].step];
            if (x->count < SQ_NOTES)
                x->note[x->count++] = DEMO_NOTES[i].note;
            x->velocity = DEMO_NOTES[i].vel;
            x->length = DEMO_NOTES[i].len;
        }
}

// The pattern of a chain slot into dst: a bank place (1..16: what it will hold when a write still waits, else the flash) or a
// demo pattern (17..20). 1 = done
static int song_read_slot(int slot, sq_pattern_t *dst)
{
    int n;
    if (slot > SONG_BANK && slot <= SONG_SLOTS) {
        demo_pattern(slot - SONG_BANK - 1, dst);
        return 1;
    }
    if (slot < 1 || slot > SONG_BANK)
        return 0;
    if (bankpat_slot == slot && !bankpat_clear)       // saved while the chain plays: written when the sound stops
        return bankpat_len > 0 && pp_unpack(dst, bankpat_buf, bankpat_len);
    if (!flash_ok)
        return 0;
    n = pat_read(&st_io, PAT_BANK1 + slot - 1, pat_buf, (int)sizeof pat_buf);
    return n > 0 && pp_unpack(dst, pat_buf, n);
}

static uint16_t song_bad;                             // bank places that would not read: the chain passes over them

static int song_service(uint32_t now)
{
    static uint32_t retry_at;
    static int8_t shown_idx = -2;
    int changed = 0, another, i;
    uint32_t f;
    const uint8_t gen = song_gen;                     // what we prepare is only good for this start of the chain
    song_used = bankpat_used & (uint16_t)~song_bad;
    if (song_switched) {                              // a pattern took over, in the interrupt
        song_switched = 0;
        f = irq_save();
        stepedit.held = stepedit.acted = 0;
        se_page(&stepedit, 0, pattern.length[seq_track()]);
        seqrec.cursor = 0;
        irq_restore(f);
        changed = 1;
    }
    if (!song_run) {
        song_bad = 0;
        if (shown_idx != -2) {
            shown_idx = -2;
            changed = 1;
        }
        return changed;
    }
    if (song_wait) {                                  // the first pattern of the chain
        if (song_read_slot(song_want, pattern_idle())) {
            pu_keep(&pat_undo, &pattern);             // the pattern that was there can be got back with EDIT + SEQ
            f = irq_save();
            if (song_wait && song_run && song_gen == gen) {
                pattern_p = pattern_idle();           // the chain's first pattern plays
                songp.ticks = 0;
                next_ready = 0;
                pattern_replaced_locked();
                song_wait = 0;
                irq_restore(f);
                pattern_touched();
            } else {
                irq_restore(f);                       // stopped or loaded meanwhile: nothing changes
            }
        } else {
            song_run = song_wait = 0;                 // it could not be read: the pattern as it is, no chain
        }
        changed = 1;
    } else if (!next_ready && now >= retry_at) {      // the one after this entry's bars
        f = irq_save();
        i = songplay_peek(&songp, &song, song_used, &another);
        irq_restore(f);
        if (another && i >= 0) {
            const int slot = song.e[i][0];
            if (song_read_slot(slot, pattern_idle())) {
                f = irq_save();
                if (song_gen == gen && !next_ready) {
                    next_idx = (int8_t)i;
                    next_ready = 1;
                }
                irq_restore(f);
            } else if (slot >= 1 && slot <= SONG_BANK) {
                song_bad |= (uint16_t)(1u << (slot - 1));      // pass over it from now on
                retry_at = now + 50u;
            } else {
                retry_at = now + 200u;
            }
        }
    }
    if (songp.idx != shown_idx) {
        shown_idx = songp.idx;
        changed = 1;
    }
    return changed;
}
