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

// the first eleven 0..127 (mode 0..2: low, band, high pass)
typedef struct {
    int timbre, color, cutoff, resonance, mode, attack, decay, sustain, release, fenv_amount, fenv_decay;
    int lfo_wave;                             // 0 triangle, 1 saw, 2 square, 3 sample and hold
    int lfo_speed, lfo_depth;                 // 0..127
    int lfo_target;                           // 0 pitch, 1 cutoff, 2 timbre, 3 volume
    int octave, tune;                         // 0..6 and 0..24; 3 and 12 are unshifted
    int glide;                                // 0..127: 15 ms .. 1.5 s
    int bend;                                 // the bend range in semitones, 1..24 (used where MIDI is read)
    int mono;                                 // part 2 (poly) played as one voice
    int level;                                // 0..127: loudness, 64 = 1x, 127 = about 4x
    int shape;                                // parts 0..2: 0 Analog, 1 PM, 2 Fold, 3 Warp, 4 Reso, 5 Formant
    int send_delay, send_reverb, send_chorus; // 0..127: how much goes to the shared effects
} gb_patch_t;

void gb_init(void);                          // 44100 Hz; everything silent, default patches, parts reset
void gb_default_patch(gb_patch_t *p);
void gb_set_patch(const gb_patch_t *p);      // every part; out-of-range values are clamped
void gb_part_patch(int part, const gb_patch_t *p);          // 0, 1 mono, 2 poly (and the spare voices)

void gb_voice_on(int voice, int note, int velocity);        // from silence, or retrigger; others ignored
void gb_voice_glide(int voice, int note);                   // change pitch without retriggering
void gb_voice_steal(int voice, int note, int velocity);     // fade over one block, then start the note
void gb_voice_off(int voice);                               // release
int gb_shed_voice(void);                                    // overload: the quietest voice fades out (released ones first); 0 none
void gb_kill(int voice);                                    // stop at once, no release (overload)
void gb_bend(int part, float semitones);
void gb_wheel(int part, float position);

// The same in parts, so two cores can share a slice. In this order: gb_render_lfo steps the LFOs and deals the sounding
// voices to share 0 and share 1; gb_render_effects and the two gb_render_voices may then run at the same time on either
// core; gb_render_finish puts them together. Nothing else may change a voice or the effects until the slice is finished.
// The effects work on what was sent in the slice before, so their sound is one slice late.
void gb_render_lfo(void);
void gb_render_effects(float *wet, int n);                  // replaces wet
void gb_render_voices(float *out, int n, int share);        // -1 every voice, else that share; replaces out
void gb_render_finish(float *out, const float *other, const float *wet, int n);   // adds other and wet (may be 0), drums, clip
void gb_fx_weight(int voices);                              // 0..8 (3): the effects count as so many voices when dealing
int gb_fx_weight_now(void);
void gb_effects_silence(void);                              // every tail, and what was still to be processed
void gb_render(float *out, int n);           // mono, n <= GB_BLOCK, replaces out; within -1..1
int gb_active(void);                         // voices still sounding
int gb_voice_active(int voice);
int gb_voice_note(int voice);                // the sounding (or about to start) note, -1 if silent
#ifdef GB_TEST
void gb_test_poison(int voice);              // put a NaN in the voice's filter
int gb_test_share(int voice);                // the share it was dealt to, -1 if silent
float gb_test_pitch(int voice);              // the note it is at, mid-glide
#endif

#ifdef __cplusplus
}
#endif
#endif
