// SPDX-License-Identifier: GPL-3.0-or-later
// The sound engine's C interface: voices. Notes for the instrument go through parts.h.
// No hardware access: it builds for the FM-1 and for the Mac.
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

void gb_init(void);                          // 44100 Hz; everything silent, default patches, parts reset
void gb_default_patch(gb_patch_t *p);
void gb_set_patch(const gb_patch_t *p);      // every part; out-of-range values are clamped
void gb_part_patch(int part, const gb_patch_t *p);          // 0, 1 mono, 2 poly (and the spare voices)

void gb_voice_on(int voice, int note, int velocity);        // from silence, or retrigger; others ignored
void gb_voice_glide(int voice, int note);                   // change pitch without retriggering
void gb_voice_steal(int voice, int note, int velocity);     // fade over one block, then start the note
void gb_voice_off(int voice);                               // release
void gb_kill(int voice);                                    // stop at once, no release (overload)
void gb_bend(int part, float semitones);

void gb_render(float *out, int n);           // mono, n <= GB_BLOCK, replaces out; within -1..1
int gb_active(void);                         // voices still sounding
int gb_voice_active(int voice);
int gb_voice_note(int voice);                // the sounding (or about to start) note, -1 if silent
#ifdef GB_TEST
void gb_test_poison(int voice);              // put a NaN in the voice's filter
#endif

#ifdef __cplusplus
}
#endif
#endif
