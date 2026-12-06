// SPDX-License-Identifier: GPL-3.0-or-later
// The instrument's parts: which voice plays which note, and what gives way.
//   part 0 (instrument part 2): mono, voice 0     part 1 (part 3): mono, voice 1     part 2 (part 4): poly, voices 2..5
#ifndef GB_PARTS_H
#define GB_PARTS_H
#include "gb.h"
#ifdef __cplusplus
extern "C" {
#endif

#define GB_PARTS 5                                      // 0, 1 mono, 2 poly, 3 wavetable, 4 Bytebeat

void gb_parts_reset(void);                              // forget every held note (gb_init calls it)
void gb_part_note_on(int part, int note, int velocity); // velocity 1..127; 0 = note off
void gb_part_note_off(int part, int note);
void gb_part_sustain(int part, int down);
void gb_part_bend(int part, float semitones);
void gb_part_wheel(int part, float position);             // -1..1 of the patch's bend range, follows its changes
void gb_part_all_off(int part);                         // release everything
void gb_part_kill(int part);                              // all sound off: its voices stop at once, pedal and keys forgotten
void gb_panic(void);                                    // every voice stops at once
int gb_part_voice(int part);                            // its first voice
void gb_parts_mode(int part, int mono);                 // part 2 only; a change releases its notes

#ifdef __cplusplus
}
#endif
#endif
