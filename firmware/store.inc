// SPDX-License-Identifier: GPL-3.0-or-later
// Saving on the unit (store.h): the state the panel and MIDI change, kept as an autosave and eight slots. A write
// mutes the audio: the flash cannot be read while it is written, and the sound's code runs from it.
static int st_inside(uint32_t off, uint32_t n) { return FL_IN(off, n, PAT_BASE, STORE_BASE + STORE_OBJECTS * 2u * STORE_SECTOR); }
static int st_read(uint32_t off, void *dst, uint32_t n)
{
    return st_inside(off, n) ? ota_fread(off, dst, n) : -1;   // update.inc: 256-byte windows, interrupts off
}
static int st_erase(uint32_t off)
{
    uint32_t took;
    if (!st_inside(off, STORE_SECTOR))
        return -1;
    fm1_wdt_feed();
    return fl_erase4k(off, &took);
}
static int st_prog(uint32_t off, const void *src, uint32_t n)     // src in RAM
{
    return st_inside(off, n) ? fl_write(off, src, n) : -1;
}
static const flash_io_t st_io = {st_read, st_erase, st_prog};

// A flash operation with the audio muted around it (a write silences the instrument for a moment), only on the expected
// chip: rc = -1 without it.
#define FLASH_QUIET(rc, ...) do { if (flash_ok) { audio_mute(); (rc) = (__VA_ARGS__); audio_unmute(); } else { (rc) = -1; } } while (0)

static autosave_t autos;
static state_t autosaved;                             // what object 0 holds: not written again if nothing differs
static uint8_t current_slot;                          // 1..8 last loaded or saved, 0 none
static uint8_t slot_used[STORE_OBJECTS];
static pending_t pending;                             // a save waiting for silence
static uint32_t saves, store_err;
static uint8_t bank_dirty;                            // own sounds changed in RAM, not yet written
static uint8_t save_wait;                             // GLO: a SAVE press waits for echoes too

// The patterns in the flash (patstore.h). Like every write these mute the audio and run only while nothing sounds.
#define AUTOSAVE_RETRIES 5u                           // a refused autosave is tried again this many times
static int factory_shown;                             // the reset gesture's count on screen (reset_gesture.h)
static uint32_t autosave_failed_until;                // the screen says the autosave failed
static uint32_t clear_note_until;                     // the screen says a track was cleared
static uint32_t pat_full_until;                        // the screen says a pattern was too full to keep
static uint32_t pattern_saved_sum;                    // the checksum of the pattern the flash holds as the working one
static int pattern_saved_len;
static uint8_t pattern_saved_sum_valid;
static uint8_t pending_pat[PAT_PAYLOAD];              // the pattern as it was when a set's SAVE was pressed
static int pending_patlen;                            // its length; 0: none to write
static uint8_t pending_patclear;                      // no pattern to keep (too full): the set's old one is erased
static uint8_t bankpat_buf[PAT_PAYLOAD];              // the bank: a pattern waiting to be written when nothing sounds
static int bankpat_len;
static uint8_t bankpat_slot, bankpat_clear;           // 1..16 waiting (0 none); clear it instead
static uint16_t bankpat_used;                         // bit n: bank place n holds a pattern

static int pattern_flash_write(int slot, const uint8_t *packed, int len)   // 0 = written
{
    int rc;
    FLASH_QUIET(rc, pat_write(&st_io, slot, packed, len));
    if (rc)
        store_err++;
    else
        saves++;
    return rc;
}
static int pattern_flash_clear(int slot)
{
    int rc;
    FLASH_QUIET(rc, pat_clear(&st_io, slot));
    if (rc)
        store_err++;
    return rc;
}

static void state_capture(state_t *s)
{
    uint32_t p, f;
    uint8_t v[SP_COUNT];
    state_defaults(s);
    f = irq_save();                                   // MIDI changes patches in the audio interrupt
    s->selected = (uint8_t)selected;
    s->slot = current_slot;
    drums_capture(s);
    s->key = scaling.key;
    s->scale = scaling.scale;
    s->mode = scaling.mode;
    st_copy(s->fx, fx_now, FX_COUNT);
    s->bpm = tempo.manual;                            // the knob's: a clocked tempo is never saved
    s->save_wait = save_wait;
    s->rec_free = seqrec.mode;
    s->countin = countin_bars;
    s->song = song;
    for (p = 0; p < SQ_SYNTHS; p++)
        st_copy(s->arp[p], &arps[p].set, sizeof arps[p].set);
    s->seq_sync = seq_sync;
    for (p = 0; p < GB_PARTS; p++) {
        patch_values_locked((int)p, v);
        state_set_part(s, (int)p, v, &browse[p]);
    }
    irq_restore(f);
    state_clamp(s);
}

// The arpeggiators' settings of a set (loading one, INIT, boot): what the old settings played ends. An undo does not
// bring them back: they are not one of its steps.
static void arps_apply(const state_t *s)
{
    uint32_t f = irq_save();
    int p;
    for (p = 0; p < SQ_SYNTHS; p++) {
        arp_part_off(p);
        st_copy(&arps[p].set, s->arp[p], sizeof arps[p].set);
    }
    irq_restore(f);
}

// The song chain of a set (loading one, INIT, boot). A chain that was running is let go: the pattern goes on as it is.
static void song_apply(const state_t *s)
{
    uint32_t f = irq_save();
    song = s->song;
    song_run = song_wait = 0;                         // (a start that was waiting for its first pattern too)
    song_gen++;
    next_ready = 0;
    if (song_cur > (song.len < SONG_MAX ? song.len : SONG_MAX - 1))
        song_cur = (uint8_t)(song.len < SONG_MAX ? song.len : SONG_MAX - 1);
    irq_restore(f);
}

static void state_apply(const state_t *s)             // s is in range (store_load clamps)
{
    uint32_t p;
    uint8_t v[SP_COUNT];
    browse_t b;
    for (p = 0; p < GB_PARTS; p++) {
        state_get_part(s, (int)p, v, &b);
        part_load((int)p, v, &b);
    }
    scaling.key = s->key;                             // the notes held now keep their own release (note maps)
    scaling.scale = s->scale;
    scaling.mode = s->mode;
    drums_apply(s);
    st_copy(fx_now, s->fx, FX_COUNT);
    save_wait = s->save_wait;
    {
        uint32_t f = irq_save();
        tempo_set(&tempo, s->bpm);
        irq_restore(f);
    }
    fx_apply();
}

// 0 = written. Only with the expected flash chip, and only called while nothing sounds.
static int state_write(int obj, const state_t *s)
{
    static state_t buf;                               // the flash driver programs from RAM
    int rc;
    st_copy(&buf, s, sizeof buf);
    FLASH_QUIET(rc, store_save(&st_io, obj, &buf));
    if (rc)
        store_err++;
    else {
        saves++;
        slot_used[obj] = 1;
    }
    return rc;
}

// A set emptied, under the same conditions as state_write. 0 = it is empty now.
static int state_erase(int obj)
{
    int rc;
    FLASH_QUIET(rc, store_clear(&st_io, obj));
    if (rc)
        store_err++;
    else {
        saves++;
        slot_used[obj] = 0;
    }
    return rc;
}

// The owner's sounds, once nothing sounds. 0 = nothing to do or still waiting, 1 = written, -1 = failed.
static int bank_write(void)
{
    int rc = -1;
    if (!bank_dirty || save_held(music_on(), gb_fx_ringing(), save_wait))
        return 0;
    bank_dirty = 0;
    FLASH_QUIET(rc, bank_save(&st_io, &bank));       // the bank is in RAM, as the flash driver needs
    if (rc) {
        store_err++;
        parts_unsaved();                              // the autosave and 00 keep what could not be written
        return -1;
    }
    saves++;
    return 1;
}

// FACTORY RESET (reset_gesture.h): the patterns, the owner's sounds and the saved state go, silently. The kits and the code are
// never inside this range. 0 = every sector erased.
static int factory_reset(void)
{
    uint32_t off;
    int rc = flash_ok ? 0 : -1;
    if (rc)
        return rc;
    audio_mute();
    for (off = PAT_BASE; off < STORE_BASE + STORE_OBJECTS * 2u * STORE_SECTOR; off += STORE_SECTOR)
        rc |= st_erase(off);
    audio_unmute();
    if (rc)
        store_err++;
    return rc;
}

static void store_boot(void)                          // after midi_init (the defaults) and the flash check
{
    state_t s;
    int o;
    if (!flash_ok)
        return;
    pat_heal(&st_io, pat_buf);                        // a pattern write that a power cut left half done is finished
    bank_load(&st_io, &bank);
    for (o = 1; o < STORE_OBJECTS; o++)
        slot_used[o] = (uint8_t)store_load(&st_io, o, &s);
    if (store_load(&st_io, 0, &s)) {
        state_apply(&s);
        arps_apply(&s);
        song_apply(&s);
        seqrec.mode = s.rec_free;                     // the instrument's own: not part of a load or an undo
        countin_bars = s.countin;
        seq_sync = s.seq_sync;
        selected = s.selected;
        current_slot = s.slot;
    }
    state_capture(&autosaved);
    for (o = 0; o < 16; o++)
        if (pat_read(&st_io, PAT_BANK1 + o, pat_buf, (int)sizeof pat_buf) > 0)
            bankpat_used |= (uint16_t)(1u << o);
    {
        const int n = pat_read(&st_io, PAT_CURRENT, pat_buf, (int)sizeof pat_buf);
        if (n > 0 && pp_unpack(&pattern, pat_buf, n)) {   // a damaged one reads as empty
            pattern_saved_sum = store_crc(0xFFFFFFFFu, pat_buf, (uint32_t)n);
            pattern_saved_len = n;
            pattern_saved_sum_valid = 1;
        }
    }
}

// Every pass of the main loop: write the autosave once the changes have settled and it is quiet.
static void store_autosave(int changed, uint32_t now)
{
    static uint8_t pfails, sfails;                    // writes that failed in a row: tried again, a few times, per change
    static autosave_t pautos;
    static uint32_t seen_edits;
    state_t s;
    const int edited = pattern_edits != seen_edits;
    seen_edits = pattern_edits;
    if (edited)
        pfails = 0;                                   // a new change: its writes are tried afresh
    if (changed)
        sfails = 0;
    if (autosave_due(&pautos, edited, music_on(), gb_fx_ringing(), now) && pattern_unsaved) {
        const int n = pp_pack(&pattern, pat_buf, PP_MAX);
        const uint32_t sum = n > 0 ? store_crc(0xFFFFFFFFu, pat_buf, (uint32_t)n) : 0;
        if (n > 0 && pattern_saved_sum_valid && sum == pattern_saved_sum && n == pattern_saved_len) {
            pattern_unsaved = 0;                      // edited and put back: what is in the flash is this already
        } else if (n > 0 && !pattern_flash_write(PAT_CURRENT, pat_buf, n)) {
            pattern_unsaved = 0;
            pfails = 0;
            pattern_saved_sum = sum;
            pattern_saved_len = n;
            pattern_saved_sum_valid = 1;
        } else if (n < 0) {
            pat_full_until = now + 1500u;
            screen_dirty = 1;
        } else {
            if (++pfails <= AUTOSAVE_RETRIES) {
                pautos.pending = 1;                   // the chip refused: again after the usual wait
                pautos.since = now;
            }
            autosave_failed_until = now + 1500u;      // and the screen always says so
            screen_dirty = 1;
        }
    }
    if (!autosave_due(&autos, changed, music_on(), gb_fx_ringing(), now))
        return;
    state_capture(&s);
    if (st_same(&s, &autosaved, sizeof s))
        return;
    if (!state_write(0, &s)) {
        st_copy(&autosaved, &s, sizeof s);
        sfails = 0;
    } else {
        if (++sfails <= AUTOSAVE_RETRIES) {
            autos.pending = 1;
            autos.since = now;
        }
        autosave_failed_until = now + 1500u;
        screen_dirty = 1;
    }
}
