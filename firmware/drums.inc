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
static uint8_t custom_map[KIT_LANES][2];              // the custom kit: for each lane the kit (an index of kit_ptr) and the lane it plays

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

// where the kit is in the list the knob turns through: the real kits, then CUSTOM
static int kit_pos(void) { return drum_kit == KIT_CUSTOM ? (int)kit_count : (int)drum_kit; }

// the lanes play what the map says (a kit that is not there: that lane is silent). Call inside an irq_save stretch.
static void custom_apply_locked(void)
{
    int l;
    for (l = 0; l < KIT_LANES; l++) {
        const uint32_t k = custom_map[l][0];
        gb_drum_lane_source(l, k < kit_count ? (const void *)kit_ptr[k] : 0, custom_map[l][1]);
    }
}

static void kit_select(int pos)                       // 0 .. kit_count - 1 the kits, kit_count the custom one
{
    uint32_t f;
    if (!kit_count)
        return;
    pos = pos < 0 ? 0 : pos > (int)kit_count ? (int)kit_count : pos;
    if (pos != kit_pos()) {
        f = irq_save();
        if (pos == (int)kit_count) {
            drum_kit = KIT_CUSTOM;
            gb_drum_stop_all();
            custom_apply_locked();
        } else {
            drum_kit = (uint8_t)pos;
            gb_drum_kit(kit_ptr[drum_kit]);
        }
        irq_restore(f);
        state_changed = 1;
    }
}

// A drum key held and PRESETS turned: that lane's sound is another lane of some kit. The first time, the custom kit starts as
// a copy of the kit that was playing. 1 = something changed.
static int custom_edit(int lane, int dir)
{
    uint32_t f;
    int moved;
    if (!kit_count || lane < 0 || lane >= KIT_LANES)
        return 0;
    if (drum_kit != KIT_CUSTOM)
        custom_identity(custom_map, drum_kit);
    f = irq_save();
    moved = custom_turn(custom_map, lane, dir, (int)kit_count);
    if (moved || drum_kit != KIT_CUSTOM) {
        drum_kit = KIT_CUSTOM;
        gb_drum_stop_all();
        custom_apply_locked();
    }
    if (moved)
        gb_drum_hit(lane, 100);                       // hear it (with the interrupts off, as the keys do)
    irq_restore(f);
    state_changed = 1;
    return 1;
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
    for (l = 0; l < KIT_LANES; l++) {
        s->custom[l][0] = custom_map[l][0];
        s->custom[l][1] = custom_map[l][1];
    }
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
    for (l = 0; l < KIT_LANES; l++) {
        custom_map[l][0] = s->custom[l][0];
        custom_map[l][1] = s->custom[l][1];
    }
    f = irq_save();
    if (s->kit == KIT_CUSTOM && kit_count) {
        drum_kit = KIT_CUSTOM;
        gb_drum_stop_all();
        custom_apply_locked();
    } else {
        drum_kit = (uint8_t)(s->kit < kit_count ? s->kit : 0);
        gb_drum_kit(kit_count ? kit_ptr[drum_kit] : 0);
    }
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
        if (drum_kit == KIT_CUSTOM) {                 // lanes that pointed at the new kit sound again
            uint32_t f = irq_save();
            custom_apply_locked();
            irq_restore(f);
        }
    }
}

static void user_kit_drop(void)                       // before its flash is rewritten
{
    uint32_t f;
    if (!user_listed)
        return;
    user_listed = 0;
    kit_count--;
    if (drum_kit == KIT_CUSTOM) {                     // the lanes that played it go quiet; the rest go on
        uint32_t f = irq_save();
        custom_apply_locked();
        irq_restore(f);
    } else if (drum_kit >= kit_count) {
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
