// SPDX-License-Identifier: GPL-3.0-or-later
// The sequencer's parameter locks reach the sounds: once for each slice, a part or drum lane whose locks changed gets one
// new sound, built from its own values with the locks laid over. Runs in the audio interrupt. Included after midi.inc.
#define SEQ_LOCK_LANES 4                              // at most this many sounds rebuilt in one slice
static void seq_apply_locks(void)
{
    static int at;
    int served, k;
    served = lm_next(&lockmix, &at, SEQ_LOCK_LANES, 0);   // a few lanes in a slice: the rest follow in the next
    for (k = 0; k < served; k++) {
        const int lane = lockmix.taken[k];
        if (lane < SQ_SYNTHS) {
            uint8_t base[SP_COUNT], v[SP_COUNT];
            gb_patch_t p = patches[lane];
            int i;
            patch_values_locked(lane, base);
            lm_values(&lockmix, lane, base, v, SP_COUNT);
            for (i = 0; i < SP_COUNT; i++)
                ((int *)&p)[i] = v[i];
            gb_part_patch(lane, &p);
        } else if ((uint32_t)(lane - SQ_SYNTHS) < KIT_LANES) {
            drum_lane_apply((uint32_t)(lane - SQ_SYNTHS), &lockmix);
        }
    }
}
