// SPDX-License-Identifier: GPL-3.0-or-later
// The effects shared by every part: their settings (one table for the engine, the knobs, the screen and storage).
// No hardware access: it builds for the FM-1 and for the Mac.
#ifndef GB_FX_H
#define GB_FX_H
#include <stdint.h>

enum { FX_TIME, FX_FEEDBACK, FX_TONE, FX_DELAY_LEVEL, FX_SIZE, FX_DAMP, FX_FROM_DELAY, FX_REVERB_LEVEL, FX_SPEED,
       FX_DEPTH, FX_CHORUS_LEVEL, FX_DRUM_REVERB, FX_DRUM_CHORUS, FX_COUNT };
#define FX_TIMES 11                                  // FX_TIME: note values (firmware/tempo.h)
static const uint8_t FX_DEFAULT[FX_COUNT] = {7, 51, 64, 127, 64, 64, 0, 127, 30, 64, 127, 0, 0};
static const uint8_t FX_MAX[FX_COUNT] = {FX_TIMES - 1, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127, 127};
#define BPM_MIN 40
#define BPM_MAX 240
#define BPM_DEFAULT 120

#endif
