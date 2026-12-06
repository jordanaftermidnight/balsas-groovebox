// SPDX-License-Identifier: GPL-3.0-or-later
// The effects shared by every part: their settings (one table for the engine, the knobs, the screen and storage).
// No hardware access: it builds for the FM-1 and for the Mac.
#ifndef GB_FX_H
#define GB_FX_H
#include <stdint.h>
#include "gb.h"                                      // GB_BLOCK

enum { FX_TIME, FX_FEEDBACK, FX_TONE, FX_DELAY_LEVEL, FX_SIZE, FX_DAMP, FX_FROM_DELAY, FX_REVERB_LEVEL, FX_SPEED,
       FX_DEPTH, FX_CHORUS_LEVEL, FX_DRUM_REVERB, FX_DRUM_CHORUS, FX_COUNT };
#define FX_TIMES 11                                  // FX_TIME: note values (firmware/tempo.h)
static const uint8_t FX_DEFAULT[FX_COUNT] = {7, 51, 64, 127, 64, 64, 0, 127, 30, 64, 127, 0, 0};
static const uint8_t FX_MAX[FX_COUNT] = {FX_TIMES - 1, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127};
#define BPM_MIN 40
#define BPM_MAX 240
#define BPM_DEFAULT 120

// One delay, one reverb, one chorus, mono. Delay: 3 s of 16-bit; reverb: 8 combs and 4 all-passes (Freeverb's mono
// lengths, floats); chorus: 2048 samples of 16-bit.
#define FX_DELAY_LEN 132304u
#define FX_REVERB_LEN (11024u + 1563u)
#define FX_CHORUS_LEN 2048u
#define FX_MEM_BYTES (FX_DELAY_LEN * 2u + FX_REVERB_LEN * 4u + FX_CHORUS_LEN * 2u)

#ifdef __cplusplus
extern "C" {
#endif
// Nothing here locks: the caller keeps these and gb_fx_process from running at once.
void gb_fx_reset(void);                              // no memory, default settings
void gb_fx_memory(void *mem);                        // FX_MEM_BYTES, zeroed; 0: no effects
void gb_fx_set(const uint8_t v[FX_COUNT]);           // clamped. FX_TIME and the drum sends are not read here
void gb_fx_delay_seconds(float s);                   // 0.001 .. 3; slides there unless nothing is ringing
// n <= GB_BLOCK. Adds the wet sound to out; the three inputs are what was sent to delay, reverb and chorus.
void gb_fx_process(const float *delay_in, const float *reverb_in, const float *chorus_in, float *out, int n);
void gb_fx_silence(void);                            // every tail gone, from the next sample
int gb_fx_ringing(void);                             // something sent or sounding within the last delay time
void gb_fx_reverb_allow(int yes);
#ifdef GB_TEST
int gb_fx_test_nonzero(void);                        // samples and filter states that are not exactly zero
void gb_fx_test_positions(uint32_t value);            // every position in the lines set to this, as a misread would
#endif
#ifdef __cplusplus
}
#endif

#endif
