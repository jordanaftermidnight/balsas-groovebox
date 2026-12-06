// SPDX-License-Identifier: GPL-3.0-or-later
// The drum part: which kit, and each lane's level, tune and decay. The kits lie in flash at KITS_ADDR (build.py).
#define KITS_MAX 8

static const kit_head_t *kit_ptr[KITS_MAX];
static uint32_t kit_count;
static uint8_t drum_kit;
static uint8_t drum_lane[KIT_LANES][3];               // level, tune, decay
static uint8_t drum_shape_[KIT_LANES][5];             // sweep, filter, drive, crunch, delay send
static uint32_t builtin_count;
static uint8_t user_listed;                           // the uploaded kit is the last in the list

static void lane_send(uint32_t lane)
{
    uint32_t f = irq_save();
    gb_drum_lane((int)lane, drum_lane[lane][0], drum_lane[lane][1], drum_lane[lane][2]);
    gb_drum_shape((int)lane, drum_shape_[lane][0], drum_shape_[lane][1], drum_shape_[lane][2], drum_shape_[lane][3]);
    gb_drum_send((int)lane, drum_shape_[lane][4]);
    lockmix.dirty |= (uint16_t)(1u << (SQ_SYNTHS + (int)lane));       // the locks go back over it
    irq_restore(f);
}

// In the audio interrupt (the sequencer's locks): the lane's settings with the locks laid over. No irq_save here: its
// irq_restore would turn interrupts on.
static void drum_lane_apply(uint32_t lane, const lockmix_t *m)
{
    uint8_t base[8], v[8];
    uint32_t i;
    for (i = 0; i < 3u; i++)
        base[i] = drum_lane[lane][i];
    for (i = 0; i < 5u; i++)
        base[3u + i] = drum_shape_[lane][i];
    lm_values(m, SQ_SYNTHS + (int)lane, base, v, 8);
    gb_drum_lane((int)lane, v[0], v[1], v[2]);
    gb_drum_shape((int)lane, v[3], v[4], v[5], v[6]);
    gb_drum_send((int)lane, v[7]);
}

static void kit_select(int kit)
{
    uint32_t f;
    if (!kit_count)
        return;
    kit = kit < 0 ? 0 : kit >= (int)kit_count ? (int)kit_count - 1 : kit;
    if (kit != drum_kit) {
        drum_kit = (uint8_t)kit;
        f = irq_save();
        gb_drum_kit(kit_ptr[drum_kit]);
        irq_restore(f);
        state_changed = 1;
    }
}

static uint8_t *drum_value(uint32_t lane, int id)     // id: D_LEVEL..D_SEND
{
    return id < D_SWEEP ? &drum_lane[lane][id] : &drum_shape_[lane][id - D_SWEEP];
}

static void drum_change(uint32_t lane, int id, int value)
{
    *drum_value(lane, id) = (uint8_t)value;
    lane_send(lane);
    state_changed = 1;
}

static void drums_capture(state_t *s)
{
    uint32_t l, i;
    s->kit = drum_kit;
    for (l = 0; l < KIT_LANES; l++)
        for (i = 0; i < 3u; i++)
            s->lane[l][i] = drum_lane[l][i];
    for (l = 0; l < KIT_LANES; l++)
        for (i = 0; i < 5u; i++)
            s->shape[l][i] = drum_shape_[l][i];
}

static void drums_apply(const state_t *s)
{
    uint32_t l, i, f;
    for (l = 0; l < KIT_LANES; l++) {
        for (i = 0; i < 3u; i++)
            drum_lane[l][i] = s->lane[l][i];
        for (i = 0; i < 5u; i++)
            drum_shape_[l][i] = s->shape[l][i];
        lane_send(l);
    }
    drum_kit = (uint8_t)(s->kit < kit_count ? s->kit : 0);
    f = irq_save();
    gb_drum_kit(kit_count ? kit_ptr[drum_kit] : 0);
    irq_restore(f);
}

// The uploaded kit, if the area holds a whole one: read in place, through the unencrypted window.
static void user_kit_add(void)
{
    const kit_head_t *h = kit_check((const void *)FL_XIP(UPLOAD_BASE), UPLOAD_ROOM);
    if (h && !user_listed && kit_count < KITS_MAX) {
        kit_ptr[kit_count++] = h;
        user_listed = 1;
        if (kit_count == 1u)
            kit_select(0);
    }
}

static void user_kit_drop(void)                       // before its flash is rewritten
{
    uint32_t f;
    if (!user_listed)
        return;
    user_listed = 0;
    kit_count--;
    if (drum_kit >= kit_count) {
        drum_kit = 0;
        f = irq_save();
        gb_drum_kit(kit_count ? kit_ptr[0] : 0);
        irq_restore(f);
        screen_dirty = 1;
        state_changed = 1;                            // the saved kit is the one now playing
    }
}

// Check the kits once (a few milliseconds), and start with the first at the default lane settings.
static void drums_boot(void)
{
    state_t s;
    uint32_t k, n = 0;
    if (KITS_BYTES)
        n = kits_count((const void *)KITS_ADDR, KITS_BYTES);
    for (k = 0; k < n && kit_count < KITS_MAX; k++) {
        const kit_head_t *h = kits_get((const void *)KITS_ADDR, KITS_BYTES, (int)k);
        if (!h)
            break;
        fm1_wdt_feed();
        kit_ptr[kit_count++] = h;
    }
    builtin_count = kit_count;
    fl_plain_window_init();                           // the data area reads as it is written
    user_kit_add();
    state_defaults(&s);
    drums_apply(&s);
}
