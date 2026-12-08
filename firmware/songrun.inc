// SPDX-License-Identifier: GPL-3.0-or-later
// The song chain, the main loop's part (seq.inc has the audio interrupt's): bring the first pattern when a chain starts, and
// the next one while the current one plays, from the pattern bank (only reads: nothing is written while a chain plays).
// Returns 1 when the screen should be drawn again.
static int song_service(uint32_t now)
{
    static uint32_t retry_at;
    static int8_t shown_idx = -2;
    int changed = 0, n, another, i;
    uint32_t f;
    song_used = bankpat_used;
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
        if (shown_idx != -2) {
            shown_idx = -2;
            changed = 1;
        }
        return changed;
    }
    if (song_wait) {                                  // the first pattern of the chain
        n = flash_ok && song_want >= 1 && song_want <= SONG_SLOTS ?
            pat_read(&st_io, PAT_BANK1 + song_want - 1, pat_buf, (int)sizeof pat_buf) : 0;
        if (n > 0 && pp_unpack(&pattern_next, pat_buf, n)) {
            const uint8_t *from = (const uint8_t *)&pattern_next;
            uint8_t *to = (uint8_t *)&pattern;
            uint32_t k;
            f = irq_save();
            for (k = 0; k < sizeof pattern; k++)
                to[k] = from[k];
            songp.ticks = 0;
            pattern_replaced_locked();
            song_wait = 0;
            irq_restore(f);
            pattern_touched();
        } else {
            song_run = song_wait = 0;                 // it could not be read: the pattern as it is, no chain
        }
        changed = 1;
    } else if (!next_ready && now >= retry_at && flash_ok) {    // the one after this entry's bars
        f = irq_save();
        i = songplay_peek(&songp, &song, song_used, &another);
        irq_restore(f);
        if (another && i >= 0) {
            n = pat_read(&st_io, PAT_BANK1 + song.e[i][0] - 1, pat_buf, (int)sizeof pat_buf);
            if (n > 0 && pp_unpack(&pattern_next, pat_buf, n)) {
                next_idx = (int8_t)i;
                next_ready = 1;
            } else {
                retry_at = now + 200u;                // not readable: the chain repeats this one, and we look again soon
            }
        }
    }
    if (songp.idx != shown_idx) {
        shown_idx = songp.idx;
        changed = 1;
    }
    return changed;
}
