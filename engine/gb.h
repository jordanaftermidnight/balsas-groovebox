// SPDX-License-Identifier: GPL-3.0-or-later
// The sound engine's C interface. No hardware access: it builds for the FM-1 and for the Mac.
#ifndef GB_H
#define GB_H
#ifdef __cplusplus
extern "C" {
#endif

#define GB_VOICES 12
#define GB_BLOCK 32

// all 0..127, mode 0..2 (low, band, high pass)
typedef struct {
    int timbre, color, cutoff, resonance, mode, attack, decay, sustain, release, fenv_amount, fenv_decay;
} gb_patch_t;

void gb_init(void);                          // 44100 Hz; everything silent
void gb_default_patch(gb_patch_t *p);
void gb_set_patch(const gb_patch_t *p);      // out-of-range values are clamped
void gb_note_on(int voice, int midi_note);   // voice 0..GB_VOICES-1; others ignored
void gb_note_off(int voice);
void gb_render(float *out, int n);           // mono, n <= GB_BLOCK, replaces out; within -1..1
int gb_active(void);                         // voices still sounding
void gb_kill(int voice);                     // stop at once, no release (overload)
#ifdef GB_TEST
void gb_test_poison(int voice);              // put a NaN in the voice's filter
#endif

#ifdef __cplusplus
}
#endif
#endif
