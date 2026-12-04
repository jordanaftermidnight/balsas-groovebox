// SPDX-License-Identifier: GPL-3.0-or-later
// Saving on the unit (store.h): the state the panel and MIDI change, kept as an autosave and eight slots. A write
// mutes the audio: the flash cannot be read while it is written, and the sound's code runs from it.
_Static_assert(sizeof(gb_patch_t) == 11u * sizeof(int), "a patch is stored as its eleven values");

static int st_inside(uint32_t off, uint32_t n) { return FL_IN(off, n, STORE_BASE, STORE_BASE + STORE_OBJECTS * 2u * STORE_SECTOR); }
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

static autosave_t autos;
static state_t autosaved;                             // what object 0 holds: not written again if nothing differs
static uint8_t current_slot;                          // 1..8 last loaded or saved, 0 none
static uint8_t slot_used[STORE_OBJECTS];
static pending_t pending;                             // a save waiting for silence
static uint32_t saves, store_err;

static void state_capture(state_t *s)
{
    uint32_t p, i, f;
    state_defaults(s);
    f = irq_save();                                   // MIDI changes patches in the audio interrupt
    s->selected = (uint8_t)selected;
    s->slot = current_slot;
    drums_capture(s);
    for (p = 0; p < GB_PARTS; p++)
        for (i = 0; i < 11u; i++)
            s->patch[p][i] = (uint8_t)((const int *)&patches[p])[i];
    irq_restore(f);
    state_clamp(s);
}

static void state_apply(const state_t *s)             // s is in range (store_load clamps)
{
    uint32_t p, i;
    for (p = 0; p < GB_PARTS; p++) {
        uint32_t f = irq_save();
        for (i = 0; i < 11u; i++)
            ((int *)&patches[p])[i] = s->patch[p][i];
        gb_part_patch((int)p, &patches[p]);
        irq_restore(f);
    }
    drums_apply(s);
}

// 0 = written. Only with the expected flash chip, and only called while nothing sounds.
static int state_write(int obj, const state_t *s)
{
    static state_t buf;                               // the flash driver programs from RAM
    int rc = -1;
    if (flash_ok) {
        st_copy(&buf, s, sizeof buf);
        audio_mute();
        rc = store_save(&st_io, obj, &buf);
        audio_unmute();
    }
    if (rc)
        store_err++;
    else {
        saves++;
        slot_used[obj] = 1;
    }
    return rc;
}

static void store_boot(void)                          // after midi_init (the defaults) and the flash check
{
    state_t s;
    int o;
    if (!flash_ok)
        return;
    for (o = 1; o < STORE_OBJECTS; o++)
        slot_used[o] = (uint8_t)store_load(&st_io, o, &s);
    if (store_load(&st_io, 0, &s)) {
        state_apply(&s);
        selected = s.selected;
        current_slot = s.slot;
    }
    state_capture(&autosaved);
}

// Every pass of the main loop: write the autosave once the changes have settled and it is quiet.
static void store_autosave(int changed, uint32_t now)
{
    state_t s;
    if (!autosave_due(&autos, changed, gb_active(), now))
        return;
    state_capture(&s);
    if (!st_same(&s, &autosaved, sizeof s) && !state_write(0, &s))
        st_copy(&autosaved, &s, sizeof s);
}
